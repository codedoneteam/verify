#include "services/open_ai_stream_assembler.hpp"

#include <utility>

#include "services/malformed_stream.hpp"

namespace verify::services {

void OpenAiStreamAssembler::consume(const json::Value& event) {
    if (json::text_member(event, "type") != "response.completed") {
        return;
    }
    const json::Value& response = json::member(event, "response");
    if (finished_ || !response.is_object()) {
        throw MalformedStream();
    }
    completed_ = response;
    finished_ = true;
}

json::Value OpenAiStreamAssembler::finish() {
    if (!finished_) {
        throw MalformedStream();
    }
    return std::move(completed_);
}

}  // namespace verify::services
