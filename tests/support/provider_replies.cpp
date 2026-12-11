#include "support/provider_replies.hpp"

#include <utility>

namespace verify::test_support {
namespace {

json::Object search_result_block(std::string_view search_id, json::Array hits) {
    return {
        {"type", "web_search_tool_result"},
        {"tool_use_id", search_id},
        {"content", std::move(hits)},
    };
}

json::Object search_hit(std::string_view url, std::string_view title) {
    return {{"type", "web_search_result"}, {"url", url}, {"title", title}};
}

json::Object text_block(std::string_view text, json::Array citations) {
    return {{"type", "text"}, {"text", text}, {"citations", std::move(citations)}};
}

json::Value finished(json::Array content) {
    return json::Object{
        {"stop_reason", "end_turn"},
        {"content", std::move(content)},
        {"usage", json::Object{{"server_tool_use", json::Object{{"web_search_requests", 1}}}}},
    };
}

}  // namespace

json::Value fable_reply(std::string_view text, std::string_view search_id) {
    json::Array hits{search_hit(kFactsUrl, "Primary source")};
    json::Array citations{json::Object{
        {"type", "web_search_result_location"},
        {"url", kFactsUrl},
        {"title", "Primary source"},
        {"cited_text", "Eight planets"},
    }};
    return finished(
        {search_result_block(search_id, std::move(hits)), text_block(text, std::move(citations))});
}

json::Value fable_reply_without_hits(std::string_view text, std::string_view search_id) {
    return finished({search_result_block(search_id, {}), text_block(text, {})});
}

json::Value with_stop_reason(json::Value reply, std::string_view stop_reason) {
    reply.as_object()["stop_reason"] = stop_reason;
    return reply;
}

json::Value paused_reply(json::Value reply, std::string_view container_id) {
    reply = with_stop_reason(std::move(reply), "pause_turn");
    reply.as_object()["container"] = json::Object{{"id", container_id}};
    return reply;
}

json::Value with_tokens(
    json::Value reply, std::uint64_t input_tokens, std::uint64_t output_tokens) {
    json::Object& usage = reply.as_object().at("usage").as_object();
    usage["input_tokens"] = input_tokens;
    usage["output_tokens"] = output_tokens;
    return reply;
}

json::Value with_block(json::Value reply, json::Value block) {
    reply.as_object().at("content").as_array().push_back(std::move(block));
    return reply;
}

json::Value fetch_result_block(
    std::string_view url, std::string_view title, std::string_view text) {
    return json::Object{
        {"type", "web_fetch_tool_result"},
        {"tool_use_id", "fetch1"},
        {"content",
         json::Object{
             {"type", "web_fetch_result"},
             {"url", url},
             {"retrieved_at", "2026-12-03T00:00:00Z"},
             {"content",
              json::Object{
                  {"type", "document"},
                  {"title", title},
                  {"source", json::Object{{"type", "text"}, {"data", text}}},
              }},
         }},
    };
}

json::Value document_citation_block(
    int index, std::string_view document_title, std::string_view cited_text) {
    return text_block(
        "document evidence",
        {json::Object{
            {"type", "char_location"},
            {"document_index", index},
            {"document_title", document_title},
            {"cited_text", cited_text},
        }});
}

json::Value responses_reply(std::string_view text) {
    return json::Object{
        {"status", "completed"},
        {"output",
         json::Array{
             json::Object{{"type", "reasoning"}},
             json::Object{{"type", "web_search_call"}, {"status", "completed"},
                          {"action", json::Object{{"type", "search"}}}},
             json::Object{
                 {"type", "message"},
                 {"content", json::Array{json::Object{{"type", "output_text"}, {"text", text}}}},
             },
         }},
        {"usage", json::Object{{"input_tokens", 11}, {"output_tokens", 7}}},
    };
}

json::Value external_search_reply() {
    return json::Object{
        {"results", json::Array{json::Object{{"url", "https://example.org/gemini"},
                                            {"title", "Gemini source"},
                                            {"snippet", "External finding"}}}},
    };
}

json::Value gemini_reply(std::string_view text) {
    return json::Object{
        {"text", text},
        {"finishReason", "STOP"},
        {"usageMetadata", json::Object{{"promptTokenCount", 12}, {"candidatesTokenCount", 8}}},
    };
}

}  // namespace verify::test_support
