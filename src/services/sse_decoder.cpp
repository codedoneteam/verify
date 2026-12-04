#include "services/sse_decoder.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>

#include "services/claude_stream_assembler.hpp"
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

/// Calls `on_event` with the data of every event of `wire`. An event ends at a blank line or at the
/// end of the wire; several `data:` lines of one event are joined with '\n', CRLF line ends are
/// accepted and the lines of any other field are ignored.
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

/// The places where the providers keep the type or the code of a failure, in this order: the `type`
/// of a Claude error, the `code` of an OpenAI error event and the `code` of an OpenAI failed
/// response.
std::array<std::string, 3> failure_types(const json::Value& event) {
    const json::Value& failed_response = json::member(json::member(event, "response"), "error");
    return {
        json::text_member(json::member(event, "error"), "type"),  // Claude
        json::text_member(event, "code"),                         // OpenAI, error event
        json::text_member(failed_response, "code"),               // OpenAI, failed response
    };
}

/// The same three places for the message of the failure.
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

/// What the provider calls the failure, when it does so with an identifier. Empty when the event
/// names none, or names it in any other way: the message of a provider may repeat the request, so
/// what the user sees never takes over more than an identifier.
std::string failure_kind(const std::array<std::string, 3>& types) {
    for (const std::string& type : types) {
        if (text::is_identifier(type)) {
            return type;
        }
    }
    return {};
}

/// The error that a failure event of the stream stands for.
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

/// Calls `on_event` with every event of `wire` that is valid JSON and skips the rest. The accessors
/// of `json::` read an event that is not an object as one without members.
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

/// The usage of a Claude stream up to the first event that does not belong in it.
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

/// The usage that the last event carrying a response reports: `response.completed`, and also
/// `response.incomplete` and `response.failed`, which spent what they report.
models::Usage open_ai_stream_usage(std::string_view wire) {
    models::Usage usage;
    for_each_json_event(wire, [&usage](const json::Value& event) {
        const json::Value& reported = json::member(json::member(event, "response"), "usage");
        if (reported.is_object()) {
            usage = read_usage(reported);
        }
    });
    return usage;
}

}  // namespace

json::Value decode_sse(models::Provider provider, std::string_view wire) {
    if (provider == models::Provider::Claude) {
        return assemble<ClaudeStreamAssembler>(wire);
    }
    return assemble<OpenAiStreamAssembler>(wire);
}

models::Usage stream_usage(models::Provider provider, std::string_view wire) noexcept {
    try {
        return provider == models::Provider::Claude ? claude_stream_usage(wire)
                                                    : open_ai_stream_usage(wire);
    } catch (...) {
        return {};
    }
}

}  // namespace verify::services
