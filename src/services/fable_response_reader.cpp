#include "services/fable_response_reader.hpp"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

#include "models/evidence_origin.hpp"
#include "models/failure.hpp"
#include "services/read_usage.hpp"
#include "text/blank.hpp"
#include "text/identifier.hpp"

namespace verify::services {
namespace {

using models::EvidenceOrigin;



constexpr std::string_view kLimitReachedCode = "max_uses_exceeded";


constexpr std::array<std::string_view, 8> kUnavailablePageCodes = {
    "url_not_accessible",
    "url_not_allowed",
    "unsupported_content_type",
    "content_too_large",
    "url_too_long",
    "url_not_in_prior_context",
    "invalid_tool_input",
    kLimitReachedCode,
};



std::string with_code(std::string_view message, const std::string& code) {
    std::string text(message);
    if (text::is_identifier(code)) {
        text += ": " + code;
    }
    return text;
}

bool is_unavailable_page(std::string_view code) {
    return std::ranges::find(kUnavailablePageCodes, code) != kUnavailablePageCodes.end();
}

}

FableResponseReader::FableResponseReader(models::Stage stage, EvidenceRegistry& evidence)
    : stage_(stage), evidence_(evidence) {}

void FableResponseReader::read(const json::Value& response) {
    usage_ += read_usage(json::member(response, "usage"), models::Provider::Claude);

    const json::Value& content = json::member(response, "content");
    if (!content.is_array()) {
        throw models::Failure(stage_, "INVALID_RESPONSE", "Claude response has no content array");
    }
    for (const json::Value& block : content.as_array()) {
        read_block(block);
    }
}

void FableResponseReader::read_block(const json::Value& block) {
    const std::string type = json::text_member(block, "type");
    if (type == "text") {
        read_text_block(block);
    } else if (type == "web_search_tool_result") {
        read_search_result(block);
    } else if (type == "web_fetch_tool_result") {
        read_fetch_result(json::member(block, "content"));
    } else if (
        type.ends_with("_tool_result") &&
        json::text_member(json::member(block, "content"), "type").ends_with("_error")) {
        throw models::Failure(
            stage_, "SERVER_TOOL_FAILED", "Native server tool returned an explicit error");
    }
}

void FableResponseReader::read_text_block(const json::Value& block) {
    const std::string block_text = json::text_member(block, "text");
    report_ += block_text + "\n";
    const bool has_text = !text::is_blank(block_text);
    std::set<std::string> cited_urls;
    for (const json::Value& citation : json::items(json::member(block, "citations"))) {
        const std::string url = read_citation(citation);
        if (has_text && !url.empty() && cited_urls.insert(url).second) {
            report_ += "Native source: " + url + "\n";
        }
    }
}

std::string FableResponseReader::read_citation(const json::Value& citation) {
    const std::string type = json::text_member(citation, "type");
    const std::string url = json::text_member(citation, "url");
    if (type == "web_search_result_location") {
        evidence_.add({
            .url = url,
            .title = json::text_member(citation, "title"),
            .origin = EvidenceOrigin::NativeCitation,
            .text = json::text_member(citation, "cited_text"),
        });
        return evidence_.contains(url) ? url : std::string{};
    }
    if (type == "char_location" || type == "page_location" || type == "content_block_location") {
        return read_document_citation(citation);
    }
    return {};
}



std::string FableResponseReader::read_document_citation(const json::Value& citation) {
    const json::Value& index = json::member(citation, "document_index");
    const std::string title = json::text_member(citation, "document_title");
    if (!index.is_int64() || index.as_int64() < 0) {
        return {};
    }
    const auto position = static_cast<std::size_t>(index.as_int64());
    if (position >= fetched_documents_.size()) {
        return {};
    }
    const FetchedDocument& document = fetched_documents_[position];
    if (!title.empty() && title == document.title) {
        evidence_.add({
            .url = document.url,
            .title = document.title,
            .origin = EvidenceOrigin::NativeCitation,
            .text = json::text_member(citation, "cited_text"),
        });
        if (evidence_.contains(document.url)) {
            return document.url;
        }
    }
    return {};
}

void FableResponseReader::read_search_result(const json::Value& block) {
    const json::Value& hits = json::member(block, "content");
    if (!hits.is_array()) {
        read_search_error(hits);
        return;
    }
    for (const json::Value& hit : hits.as_array()) {
        if (json::text_member(hit, "type") != "web_search_result") {
            throw models::Failure(stage_, "WEB_SEARCH_FAILED", "Unexpected Web Search result");
        }
        evidence_.add({
            .url = json::text_member(hit, "url"),
            .title = json::text_member(hit, "title"),
            .origin = EvidenceOrigin::SearchResult,
            .text = json::text_member(hit, "snippet"),
            .page_age = json::text_member(hit, "page_age"),
        });
    }
    std::string id = json::text_member(block, "tool_use_id");
    if (id.empty()) {
        throw models::Failure(stage_, "INVALID_RESPONSE", "Web Search result lacks tool_use_id");
    }
    search_ids_.insert(std::move(id));
}




void FableResponseReader::read_search_error(const json::Value& error) {
    const std::string code = json::text_member(error, "error_code");
    if (code == kLimitReachedCode) {
        ++refused_searches_;
        return;
    }
    throw models::Failure(
        stage_,
        "WEB_SEARCH_FAILED",
        with_code("Native Web Search returned an error", code));
}

void FableResponseReader::read_fetch_result(const json::Value& result) {
    const std::string type = json::text_member(result, "type");
    if (type == "web_fetch_result") {
        read_fetched_document(result);
    } else if (type == "web_fetch_tool_result_error") {
        read_fetch_error(result);
    } else {
        throw models::Failure(stage_, "WEB_FETCH_FAILED", "Unexpected Web Fetch result");
    }
}

void FableResponseReader::read_fetched_document(const json::Value& result) {
    const json::Value& document = json::member(result, "content");
    const json::Value& source = json::member(document, "source");
    const bool is_text = json::text_member(source, "type") == "text";
    std::string text = is_text ? json::text_member(source, "data") : std::string{};
    std::string url = json::text_member(result, "url");
    std::string title = json::text_member(document, "title");
    fetched_documents_.push_back({.url = url, .title = title});
    evidence_.add({
        .url = std::move(url),
        .title = std::move(title),
        .origin = text.empty() ? EvidenceOrigin::FetchDocument : EvidenceOrigin::FetchText,
        .text = std::move(text),
        .retrieved_at = json::text_member(result, "retrieved_at"),
    });
}

void FableResponseReader::read_fetch_error(const json::Value& result) {
    const std::string code = json::text_member(result, "error_code");
    if (!is_unavailable_page(code)) {
        throw models::Failure(
            stage_,
            "WEB_FETCH_FAILED",
            with_code("Native Web Fetch returned a service or protocol error", code));
    }
    unavailable_.emplace_back(code);
}

}
