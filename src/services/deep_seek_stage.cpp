#include "services/deep_seek_stage.hpp"

#include <chrono>
#include <cstddef>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

#include "models/evidence_origin.hpp"
#include "models/failure.hpp"
#include "services/responses_answer.hpp"

namespace verify::services {
namespace {

constexpr std::string_view kEndpoint = "https://api.deepseek.com/responses";
constexpr int kMaxOutputTokens = 128000;

void record_search_sources(const json::Value& response, EvidenceRegistry& evidence) {
    for (const json::Value& item : json::items(json::member(response, "output"))) {
        const json::Value& action = json::member(item, "action");
        if (json::text_member(item, "type") != "web_search_call" ||
            json::text_member(item, "status") != "completed" ||
            json::text_member(action, "type") != "search") {
            continue;
        }
        for (const json::Value& source : json::items(json::member(action, "sources"))) {
            if (json::text_member(source, "type") == "url") {
                evidence.add({
                    .url = json::text_member(source, "url"),
                    .title = json::text_member(source, "title"),
                    .origin = models::EvidenceOrigin::SearchResult,
                    .text = json::text_member(source, "snippet"),
                });
            }
        }
    }
}


std::vector<std::size_t> code_point_offsets(std::string_view text) {
    std::vector<std::size_t> offsets;
    for (std::size_t index = 0; index < text.size(); ++index) {
        const auto byte = static_cast<unsigned char>(text[index]);
        if ((byte & 0xC0U) != 0x80U) {
            offsets.push_back(index);
        }
    }
    offsets.push_back(text.size());
    return offsets;
}

using ByteRange = std::pair<std::size_t, std::size_t>;

bool is_nonnegative_integer(const json::Value& value) {
    return value.is_uint64() || (value.is_int64() && value.as_int64() >= 0);
}

std::optional<ByteRange> citation_range(
    const json::Value& annotation, const std::vector<std::size_t>& offsets) {
    const json::Value& start = json::member(annotation, "start_index");
    const json::Value& end = json::member(annotation, "end_index");
    if (!is_nonnegative_integer(start) || !is_nonnegative_integer(end)) {
        return std::nullopt;
    }
    const auto first = json::unsigned_number(start);
    const auto last = json::unsigned_number(end);
    if (first >= last || last >= offsets.size()) {
        return std::nullopt;
    }
    return ByteRange{
        offsets[static_cast<std::size_t>(first)], offsets[static_cast<std::size_t>(last)]};
}


std::string record_citations(
    const json::Value& part, std::string_view text, EvidenceRegistry& evidence) {
    const json::Array& annotations = json::items(json::member(part, "annotations"));
    if (annotations.empty()) {
        return {};
    }
    const std::vector<std::size_t> offsets = code_point_offsets(text);
    std::set<std::pair<std::string, std::optional<ByteRange>>> cited_ranges;
    std::string suffix;
    for (const json::Value& annotation : annotations) {
        if (json::text_member(annotation, "type") != "url_citation") {
            continue;
        }
        const std::string url = json::text_member(annotation, "url");
        evidence.add({
            .url = url,
            .title = json::text_member(annotation, "title"),
            .origin = models::EvidenceOrigin::NativeCitation,
        });
        const std::optional<ByteRange> range = citation_range(annotation, offsets);
        if (!evidence.contains(url) || !cited_ranges.emplace(url, range).second) {
            continue;
        }
        if (range) {
            const auto [begin, end] = *range;
            suffix += "\nNative source for «";
            suffix += text.substr(begin, end - begin);
            suffix += "»: ";
        } else {
            suffix += "\nNative source (passage unavailable): ";
        }
        suffix += url;
    }
    if (!suffix.empty()) {
        suffix += '\n';
    }
    return suffix;
}

}

DeepSeekStage::DeepSeekStage(const models::Config& config, PostFunction post)
    : config_(config), post_(std::move(post)) {}

DeepSeekStage::Result DeepSeekStage::run(const json::Object& input) const {
    constexpr auto stage = models::Stage::DeepSeek;
    const auto started = std::chrono::steady_clock::now();
    const json::Value response = post_(PostRequest{
        .provider = models::Provider::DeepSeek,
        .stage = stage,
        .url = std::string(kEndpoint),
        .body = boost::json::serialize(build_request(input)),
        .headers =
            {
                "Content-Type: application/json",
                "Authorization: Bearer " + config_.deepseek_key,
            },
        .timeout = config_.stage_timeout,
    });
    Result result;
    result.critique = read_responses_answer(
        response,
        models::Provider::DeepSeek,
        stage,
        started,
        [&result](const json::Value& part, std::string_view text) {
            return record_citations(part, text, result.sources);
        });
    bool searched = false;
    for (const json::Value& item : json::items(json::member(response, "output"))) {
        if (json::text_member(item, "type") == "message") {
            for (const json::Value& part : json::items(json::member(item, "content"))) {
                if (json::text_member(part, "type") == "output_text") {
                    result.original_critique += json::text_member(part, "text");
                }
            }
        }
        if (json::text_member(item, "type") == "web_search_call" &&
            json::text_member(item, "status") == "completed" &&
            json::text_member(json::member(item, "action"), "type") == "search") {
            searched = true;
        }
    }
    if (!searched) {
        throw models::Failure(stage, "SEARCH_NOT_PERFORMED", "DeepSeek did not perform web search");
    }
    record_search_sources(response, result.sources);
    return result;
}

json::Object DeepSeekStage::build_request(const json::Object& input) const {
    json::Object request{
        {"model", config_.deepseek_model},
        {"instructions", config_.deepseek_prompt},
        {"input", boost::json::serialize(input)},
        {"stream", true},
        {"max_output_tokens", kMaxOutputTokens},
        {"reasoning", json::Object{{"effort", "low"}}},
    };
    request["tools"] = json::Array{json::Object{{"type", "web_search"}}};
    return request;
}

}
