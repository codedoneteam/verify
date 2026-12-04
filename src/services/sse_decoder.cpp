#include "services/sse_decoder.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <utility>

#include "services/claude_stream_assembler.hpp"
#include "services/malformed_stream.hpp"
#include "services/open_ai_stream_assembler.hpp"
#include "services/upstream_error.hpp"

namespace verify::services {
namespace {

constexpr std::string_view kDataPrefix = "data:";
constexpr std::string_view kDoneMarker = "[DONE]";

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

void reject_failure_events(std::string_view type) {
    if (type == "error" || type == "response.failed" || type == "response.incomplete") {
        throw UpstreamError(
            type == "response.incomplete" ? "INCOMPLETE_RESPONSE" : "STREAM_ERROR",
            "Provider stream reported failure or incomplete response");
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
        reject_failure_events(json::text_member(event, "type"));
        assembler.consume(event);
    });
    return assembler.finish();
}

}  // namespace

json::Value decode_sse(models::Provider provider, std::string_view wire) {
    if (provider == models::Provider::Claude) {
        return assemble<ClaudeStreamAssembler>(wire);
    }
    return assemble<OpenAiStreamAssembler>(wire);
}

}  // namespace verify::services
