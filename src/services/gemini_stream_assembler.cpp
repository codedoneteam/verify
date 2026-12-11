#include "services/gemini_stream_assembler.hpp"

#include <utility>

#include "services/malformed_stream.hpp"
#include "services/upstream_error.hpp"

namespace verify::services {
namespace {

constexpr std::size_t kMaxStreamContentBytes = 16U * 1024U * 1024U;

void merge_grounding(json::Object& target, const json::Value& source) {
    const auto& chunks = json::items(json::member(source, "groundingChunks"));
    auto& all_chunks = target["groundingChunks"].as_array();
    const std::size_t offset = all_chunks.size();
    for (const auto& chunk : chunks) {
        all_chunks.push_back(chunk);
    }
    auto& all_supports = target["groundingSupports"].as_array();
    for (const auto& support : json::items(json::member(source, "groundingSupports"))) {
        if (!support.is_object()) {
            continue;
        }
        json::Object copy = support.as_object();
        json::Array indices;
        for (const auto& index : json::items(json::member(support, "groundingChunkIndices"))) {
            if (!index.is_uint64() && !(index.is_int64() && index.as_int64() >= 0)) {
                continue;
            }
            const auto value = json::unsigned_number(index);
            if (!chunks.empty()) {
                if (value < chunks.size()) {
                    indices.emplace_back(value + offset);
                }
            } else {

                indices.emplace_back(value);
            }
        }
        copy["groundingChunkIndices"] = std::move(indices);
        all_supports.emplace_back(std::move(copy));
    }
    auto& queries = target["webSearchQueries"].as_array();
    for (const auto& query : json::items(json::member(source, "webSearchQueries"))) {
        queries.push_back(query);
    }
}

}

void GeminiStreamAssembler::consume(const json::Value& event) {
    const std::size_t size = boost::json::serialize(event).size();
    if (size > kMaxStreamContentBytes - received_bytes_) {
        throw UpstreamError("RESPONSE_TOO_LARGE", "Gemini response exceeded its size limit");
    }
    received_bytes_ += size;
    if (json::member(event, "error").is_object()) {
        UpstreamError error("STREAM_ERROR", "Gemini stream reported failure");
        error.provider_message = json::text_member(json::member(event, "error"), "message")
                                     .substr(0, kMaxProviderTextBytes);
        throw error;
    }
    if (!json::text_member(json::member(event, "promptFeedback"), "blockReason").empty()) {
        throw UpstreamError("MODEL_REFUSAL", "Gemini declined the request");
    }
    const json::Value& usage = json::member(event, "usageMetadata");
    if (usage.is_object()) {
        usage_ = usage;
    }
    const json::Array& candidates = json::items(json::member(event, "candidates"));
    if (candidates.empty()) {
        return;
    }
    if (candidates.size() != 1 || !candidates.front().is_object()) {
        throw MalformedStream();
    }
    const json::Value& candidate = candidates.front();
    const json::Value& index = json::member(candidate, "index");
    if ((!index.is_null() && !index.is_int64() && !index.is_uint64()) ||
        (index.is_int64() && index.as_int64() != 0) ||
        (index.is_uint64() && index.as_uint64() != 0)) {
        throw MalformedStream();
    }
    const json::Array& parts =
        json::items(json::member(json::member(candidate, "content"), "parts"));
    const std::string reason = json::text_member(candidate, "finishReason");
    if (finished_ && (!parts.empty() || !reason.empty())) {
        throw MalformedStream();
    }
    for (const json::Value& part : parts) {
        const json::Value& thought = json::member(part, "thought");
        if (!thought.is_bool() || !thought.as_bool()) {
            text_ += json::text_member(part, "text");
        }
    }
    const json::Value& grounding = json::member(candidate, "groundingMetadata");
    if (grounding.is_object()) {
        if (grounding_.empty()) {
            grounding_ = json::Object{{"groundingChunks", json::Array{}},
                                      {"groundingSupports", json::Array{}},
                                      {"webSearchQueries", json::Array{}}};
        }
        merge_grounding(grounding_, grounding);
    }
    if (!reason.empty()) {
        if (reason != "STOP") {
            throw UpstreamError("INCOMPLETE_RESPONSE", "Gemini response did not complete");
        }
        finished_ = true;
    }
}

json::Value GeminiStreamAssembler::finish() {
    if (!finished_) {
        throw MalformedStream();
    }
    return json::Object{{"text", std::move(text_)}, {"groundingMetadata", std::move(grounding_)},
                        {"usageMetadata", std::move(usage_)}, {"finishReason", "STOP"}};
}

}
