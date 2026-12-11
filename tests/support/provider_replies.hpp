#pragma once

#include <cstdint>
#include <string_view>

#include "json/access.hpp"

namespace verify::test_support {

/// The one source that the canned search results of the tests find.
inline constexpr std::string_view kFactsUrl = "https://example.org/facts";

/// A finished Fable response: one successful web search with one hit (kFactsUrl), then `text`
/// citing that hit. Usage reports one search.
[[nodiscard]] json::Value fable_reply(
    std::string_view text = "report", std::string_view search_id = "search1");

/// Like fable_reply, but the search succeeded and found nothing.
[[nodiscard]] json::Value fable_reply_without_hits(
    std::string_view text = "report", std::string_view search_id = "search1");

/// `reply` with another stop reason.
[[nodiscard]] json::Value with_stop_reason(json::Value reply, std::string_view stop_reason);

/// `reply` as a paused turn that continues in the container `container_id`.
[[nodiscard]] json::Value paused_reply(json::Value reply, std::string_view container_id);

/// `reply` with the given tokens in its usage; its other counters stay.
[[nodiscard]] json::Value with_tokens(
    json::Value reply, std::uint64_t input_tokens, std::uint64_t output_tokens);

/// `reply` with one more content block at the end.
[[nodiscard]] json::Value with_block(json::Value reply, json::Value block);

/// A fetch result that delivered the text of a page.
[[nodiscard]] json::Value fetch_result_block(
    std::string_view url, std::string_view title, std::string_view text);

/// A text block that cites the fetched document at position `index`.
[[nodiscard]] json::Value document_citation_block(
    int index, std::string_view document_title, std::string_view cited_text);

/// A completed Responses API response: a reasoning item, then a message with `text`.
[[nodiscard]] json::Value responses_reply(std::string_view text);

/// One usable result from the external search for Gemini.
[[nodiscard]] json::Value external_search_reply();

/// A completed Gemini response with one visible text part.
[[nodiscard]] json::Value gemini_reply(std::string_view text);

}  // namespace verify::test_support
