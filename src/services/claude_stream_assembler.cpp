#include "services/claude_stream_assembler.hpp"

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <utility>

#include "services/malformed_stream.hpp"
#include "services/read_usage.hpp"

namespace verify::services {
namespace {

constexpr std::int64_t kMaxBlockIndex = 100000;

/// Position of the content block an event refers to.
std::size_t block_index(const json::Value& event) {
    const json::Value& index = json::member(event, "index");
    if (!index.is_int64() || index.as_int64() < 0 || index.as_int64() > kMaxBlockIndex) {
        throw MalformedStream();
    }
    return static_cast<std::size_t>(index.as_int64());
}

/// Appends the string member `key` of `delta` to the one of `block`, which starts out empty.
void append_text(json::Object& block, const json::Value& delta, std::string_view key) {
    if (!block.contains(key)) {
        block[key] = "";
    }
    const json::Value& addition = json::member(delta, key);
    if (!block.at(key).is_string() || !addition.is_string()) {
        throw MalformedStream();
    }
    block.at(key).as_string().append(addition.as_string());
}

void append_citation(json::Object& block, const json::Value& delta) {
    if (!block.contains("citations") || block.at("citations").is_null()) {
        block["citations"] = json::Array{};
    }
    const json::Value& citation = json::member(delta, "citation");
    if (!citation.is_object() || !block.at("citations").is_array()) {
        throw MalformedStream();
    }
    block.at("citations").as_array().push_back(citation);
}

}  // namespace

void ClaudeStreamAssembler::consume(const json::Value& event) {
    const std::string type = json::text_member(event, "type");
    if (type == "ping") {
        return;
    }
    if (finished_) {
        throw MalformedStream();
    }
    if (type == "message_start") {
        on_message_start(event);
    } else if (type == "content_block_start") {
        on_block_start(event);
    } else if (type == "content_block_delta") {
        on_block_delta(event);
    } else if (type == "content_block_stop") {
        on_block_stop(event);
    } else if (type == "message_delta") {
        on_message_delta(event);
    } else if (type == "message_stop") {
        on_message_stop();
    }
}

json::Value ClaudeStreamAssembler::finish() {
    if (!finished_) {
        throw MalformedStream();
    }
    // Not `return {std::move(message_)}`: braces would make a one-element array of the message.
    return json::Value(std::move(message_));  // NOLINT(modernize-return-braced-init-list)
}

models::Usage ClaudeStreamAssembler::usage() const {
    models::Usage usage;
    if (const json::Value* reported = message_.if_contains("usage"); reported != nullptr) {
        usage = read_usage(*reported);
    }
    usage.web_searches = std::max(usage.web_searches, searches_asked_);
    return usage;
}

void ClaudeStreamAssembler::on_message_start(const json::Value& event) {
    const json::Value& message = json::member(event, "message");
    if (started_ || !message.is_object()) {
        throw MalformedStream();
    }
    message_ = message.as_object();
    started_ = true;
}

void ClaudeStreamAssembler::on_block_start(const json::Value& event) {
    if (!started_) {
        throw MalformedStream();
    }
    const std::size_t index = block_index(event);
    const json::Value& block = json::member(event, "content_block");
    if (index != blocks_.size() || !block.is_object()) {
        throw MalformedStream();
    }
    if (json::text_member(block, "type") == "server_tool_use" &&
        json::text_member(block, "name") == "web_search") {
        ++searches_asked_;
    }
    blocks_.push_back(block);
    open_blocks_.insert(index);
}

void ClaudeStreamAssembler::on_block_delta(const json::Value& event) {
    const std::size_t index = block_index(event);
    if (!open_blocks_.contains(index)) {
        throw MalformedStream();
    }
    json::Object& block = blocks_.at(index).as_object();
    const json::Value& delta = json::member(event, "delta");
    const std::string type = json::text_member(delta, "type");
    if (type == "text_delta") {
        append_text(block, delta, "text");
    } else if (type == "thinking_delta") {
        append_text(block, delta, "thinking");
    } else if (type == "signature_delta") {
        append_text(block, delta, "signature");
    } else if (type == "input_json_delta") {
        append_input_json(index, delta);
    } else if (type == "citations_delta") {
        append_citation(block, delta);
    } else {
        // An unknown delta could corrupt a message that is sent back to continue the turn.
        throw MalformedStream();
    }
}

void ClaudeStreamAssembler::append_input_json(std::size_t index, const json::Value& delta) {
    const json::Value& fragment = json::member(delta, "partial_json");
    if (!fragment.is_string()) {
        throw MalformedStream();
    }
    input_parts_[index] += json::text(fragment);
}

void ClaudeStreamAssembler::on_block_stop(const json::Value& event) {
    const std::size_t index = block_index(event);
    if (open_blocks_.erase(index) == 0) {
        throw MalformedStream();
    }
    const auto part = input_parts_.find(index);
    if (part == input_parts_.end()) {
        return;
    }
    boost::system::error_code error;
    json::Value input = boost::json::parse(part->second, error);
    if (error || !input.is_object()) {
        throw MalformedStream();
    }
    blocks_.at(index).as_object()["input"] = std::move(input);
    input_parts_.erase(part);
}

void ClaudeStreamAssembler::on_message_delta(const json::Value& event) {
    const json::Value& delta = json::member(event, "delta");
    if (!started_ || !delta.is_object()) {
        throw MalformedStream();
    }
    for (const auto& entry : delta.as_object()) {
        message_[entry.key()] = entry.value();
    }
    merge_usage(json::member(event, "usage"));
    const json::Value& container = json::member(event, "container");
    if (container.is_object()) {
        message_["container"] = container;
    }
}

void ClaudeStreamAssembler::on_message_stop() {
    const json::Value* reason = message_.if_contains("stop_reason");
    const bool has_stop_reason = reason != nullptr && !json::text(*reason).empty();
    if (!started_ || !open_blocks_.empty() || !input_parts_.empty() || !has_stop_reason) {
        throw MalformedStream();
    }
    message_["content"] = std::move(blocks_);
    finished_ = true;
}

/// Usage arrives piecemeal: later numbers replace earlier ones, except that the counters inside
/// `server_tool_use` are merged one by one.
void ClaudeStreamAssembler::merge_usage(const json::Value& usage) {
    if (!usage.is_object()) {
        return;
    }
    if (!message_.contains("usage") || !message_.at("usage").is_object()) {
        message_["usage"] = json::Object{};
    }
    json::Object& merged = message_.at("usage").as_object();
    for (const auto& entry : usage.as_object()) {
        const bool merge_counters = entry.key() == "server_tool_use" && entry.value().is_object() &&
                                    merged.contains(entry.key()) &&
                                    merged.at(entry.key()).is_object();
        if (!merge_counters) {
            merged[entry.key()] = entry.value();
            continue;
        }
        json::Object& counters = merged.at(entry.key()).as_object();
        for (const auto& counter : entry.value().as_object()) {
            counters[counter.key()] = counter.value();
        }
    }
}

}  // namespace verify::services
