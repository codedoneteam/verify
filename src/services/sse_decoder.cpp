#include "services/sse_decoder.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>

#include "services/claude_stream_assembler.hpp"
#include "services/gemini_stream_assembler.hpp"
#include "services/malformed_stream.hpp"
#include "services/open_ai_stream_assembler.hpp"
#include "services/read_usage.hpp"
#include "services/upstream_error.hpp"
#include "text/identifier.hpp"

namespace verify::services {
namespace {

constexpr std::string_view kDataPrefix = "data:";
constexpr std::string_view kDoneMarker = "[DONE]";
constexpr std::string_view kFailureMessage =
    "Provider stream reported failure or incomplete response";
constexpr std::string_view kNamedFailureMessage = "Provider stream reported failure: ";




void for_each_event(
    std::string_view wire, const std::function<void(const std::string&)>& on_event) {
    std::string data;
    const auto flush = [&data, &on_event] {
        if (data.empty()) {
            return;
        }
        const std::string event = std::move(data);
        data.clear();
        on_event(event);
    };
    std::size_t position = 0;
    while (position < wire.size()) {
        std::size_t end = wire.find('\n', position);
        if (end == std::string_view::npos) {
            end = wire.size();
        }
        std::string_view line = wire.substr(position, end - position);
        position = end == wire.size() ? end : end + 1;
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        if (line.empty()) {
            flush();
        } else if (line.starts_with(kDataPrefix)) {
            line.remove_prefix(kDataPrefix.size());
            if (!line.empty() && line.front() == ' ') {
                line.remove_prefix(1);
            }
            if (!data.empty()) {
                data += '\n';
            }
            data += line;
        }
    }
    flush();
}




std::array<std::string, 3> failure_types(const json::Value& event) {
    const json::Value& failed_response = json::member(json::member(event, "response"), "error");
    return {
        json::text_member(json::member(event, "error"), "type"),
        json::text_member(event, "code"),
        json::text_member(failed_response, "code"),
    };
}


std::array<std::string, 3> failure_messages(const json::Value& event) {
    const json::Value& failed_response = json::member(json::member(event, "response"), "error");
    return {
        json::text_member(json::member(event, "error"), "message"),
        json::text_member(event, "message"),
        json::text_member(failed_response, "message"),
    };
}

std::string first_non_empty(const std::array<std::string, 3>& texts) {
    for (const std::string& text : texts) {
        if (!text.empty()) {
            return text;
        }
    }
    return {};
}




std::string failure_kind(const std::array<std::string, 3>& types) {
    for (const std::string& type : types) {
        if (text::is_identifier(type)) {
            return type;
        }
    }
    return {};
}


UpstreamError stream_failure(const json::Value& event) {
    const std::array<std::string, 3> types = failure_types(event);
    const std::string kind = failure_kind(types);
    UpstreamError failure(
        "STREAM_ERROR",
        kind.empty() ? std::string(kFailureMessage) : std::string(kNamedFailureMessage) + kind);
    failure.provider_error_type = first_non_empty(types);
    failure.provider_message =
        first_non_empty(failure_messages(event)).substr(0, kMaxProviderTextBytes);
    return failure;
}

void reject_failure_events(const json::Value& event) {
    const std::string type = json::text_member(event, "type");
    if (type == "response.incomplete") {
        throw UpstreamError("INCOMPLETE_RESPONSE", std::string(kFailureMessage));
    }
    if (type == "error" || type == "response.failed") {
        throw stream_failure(event);
    }
}

template <typename Assembler>
json::Value assemble(std::string_view wire) {
    Assembler assembler;
    for_each_event(wire, [&assembler](const std::string& data) {
        if (data == kDoneMarker) {
            return;
        }
        boost::system::error_code error;
        const json::Value event = boost::json::parse(data, error);
        if (error || !event.is_object()) {
            throw MalformedStream();
        }
        reject_failure_events(event);
        assembler.consume(event);
    });
    return assembler.finish();
}



void for_each_json_event(
    std::string_view wire, const std::function<void(const json::Value&)>& on_event) {
    for_each_event(wire, [&on_event](const std::string& data) {
        boost::system::error_code error;
        const json::Value event = boost::json::parse(data, error);
        if (!error) {
            on_event(event);
        }
    });
}


models::Usage claude_stream_usage(std::string_view wire) {
    ClaudeStreamAssembler assembler;
    bool broken = false;
    for_each_json_event(wire, [&assembler, &broken](const json::Value& event) {
        if (broken) {
            return;
        }
        try {
            assembler.consume(event);
        } catch (const MalformedStream&) {
            broken = true;
        }
    });
    return assembler.usage();
}



models::Usage responses_stream_usage(std::string_view wire, models::Provider provider) {
    models::Usage usage;
    for_each_json_event(wire, [&usage, provider](const json::Value& event) {
        const json::Value& reported = json::member(json::member(event, "response"), "usage");
        if (reported.is_object()) {
            usage = read_usage(reported, provider);
        }
    });
    return usage;
}

}

json::Value decode_sse(models::Provider provider, std::string_view wire) {
    if (provider == models::Provider::Claude) {
        return assemble<ClaudeStreamAssembler>(wire);
    }
    if (provider == models::Provider::Gemini) {
        return assemble<GeminiStreamAssembler>(wire);
    }
    return assemble<OpenAiStreamAssembler>(wire);
}

models::Usage stream_usage(models::Provider provider, std::string_view wire) noexcept {
    try {
        if (provider == models::Provider::Gemini) {
            models::Usage usage;
            for_each_json_event(wire, [&usage](const json::Value& event) {
                const json::Value& reported = json::member(event, "usageMetadata");
                if (reported.is_object()) {
                    const auto searches = usage.web_searches;
                    usage = read_usage(reported, models::Provider::Gemini);
                    usage.web_searches = searches;
                }
                const json::Array& candidates = json::items(json::member(event, "candidates"));
                if (!candidates.empty()) {
                    const json::Value& grounding =
                        json::member(candidates.front(), "groundingMetadata");
                    const auto searches =
                        json::items(json::member(grounding, "webSearchQueries")).size();
                    if (searches != 0) {
                        usage.web_searches += searches;
                    }
                }
            });
            return usage;
        }
        return provider == models::Provider::Claude ? claude_stream_usage(wire)
                                                    : responses_stream_usage(wire, provider);
    } catch (...) {
        return {};
    }
}

}
