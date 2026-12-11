#include "services/sse_decoder.hpp"

#include <cstdint>
#include <string>
#include <string_view>

#include "json/access.hpp"
#include "models/provider.hpp"
#include "services/gemini_stream_assembler.hpp"
#include "services/malformed_stream.hpp"
#include "support/json_builders.hpp"
#include "support/test.hpp"
#include "support/thrown.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using verify::json::items;
using verify::json::member;
using verify::json::text_member;
using verify::models::Provider;
using verify::services::decode_sse;
using verify::services::MalformedStream;
using verify::services::stream_usage;
using verify::test_support::upstream_error_of;

constexpr std::string_view kStream =
    R"(data: {"candidates":[{"index":0,"content":{"role":"model","parts":[{"text":"Internal thought","thought":true},{"text":"A review"}]},"groundingMetadata":{"groundingChunks":[{"web":{"uri":"https://example.org/source","title":"Source"}}]}}]}

data: {"candidates":[{"index":0,"content":{"role":"model","parts":[{"text":" with sources."}]},"finishReason":"STOP","groundingMetadata":{"webSearchQueries":["source A","source B"],"groundingSupports":[{"segment":{"text":"A review with sources."},"groundingChunkIndices":[0]}]}}]}

data: {"usageMetadata":{"promptTokenCount":41,"candidatesTokenCount":12,"thoughtsTokenCount":7}}

)";

TEST_CASE("Gemini stream: delivers visible text and grounding from separate SSE events") {
    const auto result = decode_sse(Provider::Gemini, kStream);

    expect_eq(text_member(result, "text"), "A review with sources.", "visible text in stream order");
    const auto& grounding = member(result, "groundingMetadata");
    const auto& chunks = items(member(grounding, "groundingChunks"));
    const auto& supports = items(member(grounding, "groundingSupports"));
    mini_test::require_eq(chunks.size(), 1U, "source from first event");
    mini_test::require_eq(supports.size(), 1U, "passage from second event");
    expect_eq(text_member(member(chunks[0], "web"), "uri"), "https://example.org/source", "URL");
    expect_eq(text_member(member(supports[0], "segment"), "text"), "A review with sources.", "passage");
    expect_eq(member(supports[0], "groundingChunkIndices"), verify::test_support::parse("[0]"),
              "passage keeps its source index");
}

TEST_CASE("Gemini stream: a source index resolves within the chunk group that supplied it") {
    constexpr std::string_view wire =
        R"(data: {"candidates":[{"content":{"parts":[{"text":"First. "}]},"groundingMetadata":{"groundingChunks":[{"web":{"uri":"https://example.org/first"}}],"groundingSupports":[{"segment":{"text":"First."},"groundingChunkIndices":[0]}]}}]}

data: {"candidates":[{"content":{"parts":[{"text":"Second."}]},"groundingMetadata":{"groundingChunks":[{"web":{"uri":"https://example.org/second"}}],"groundingSupports":[{"segment":{"text":"Second."},"groundingChunkIndices":[0]}]},"finishReason":"STOP"}]}

)";
    const auto result = decode_sse(Provider::Gemini, wire);

    expect_eq(text_member(result, "text"), "First. Second.", "visible text in stream order");
    const auto& grounding = member(result, "groundingMetadata");
    const auto& chunks = items(member(grounding, "groundingChunks"));
    const auto& supports = items(member(grounding, "groundingSupports"));
    mini_test::require_eq(chunks.size(), 2U, "sources from both events");
    mini_test::require_eq(supports.size(), 2U, "passages from both events");
    expect_eq(text_member(member(chunks[0], "web"), "uri"), "https://example.org/first", "first");
    expect_eq(text_member(member(chunks[1], "web"), "uri"), "https://example.org/second", "second");
    expect_eq(member(supports[0], "groundingChunkIndices"), verify::test_support::parse("[0]"),
              "first result keeps its index");
    expect_eq(member(supports[1], "groundingChunkIndices"), verify::test_support::parse("[1]"),
              "second result receives the next global index");
}

TEST_CASE("Gemini stream: retains the reported tokens, thinking, and Google Search counts") {
    const auto usage = stream_usage(Provider::Gemini, kStream);

    expect_eq(usage.input_tokens, std::uint64_t{41}, "prompt tokens");
    expect_eq(usage.output_tokens, std::uint64_t{19}, "answer and thinking tokens");
    expect_eq(usage.web_searches, std::uint64_t{2}, "Google Search query count");
}

TEST_CASE("Gemini stream: retains the total searches of a stream that fails") {
    constexpr std::string_view wire =
        R"(data: {"candidates":[{"groundingMetadata":{"webSearchQueries":["first","second"]}}]}

data: {"candidates":[{"groundingMetadata":{"webSearchQueries":["third"]}}],"usageMetadata":{"promptTokenCount":41}}

data: {"error":{"code":429,"message":"Quota exhausted","status":"RESOURCE_EXHAUSTED"}}

)";

    const auto usage = stream_usage(Provider::Gemini, wire);

    expect_eq(usage.input_tokens, std::uint64_t{41}, "last reported prompt token count");
    expect_eq(usage.web_searches, std::uint64_t{3}, "searches accumulated before the error");
}

TEST_CASE("Gemini stream: rejects a truncated answer that has no finish reason") {
    constexpr std::string_view wire =
        R"(data: {"candidates":[{"index":0,"content":{"parts":[{"text":"Partial"}]}}]})"
        "\n\n";

    mini_test::expect_throws<MalformedStream>(
        [wire] { static_cast<void>(decode_sse(Provider::Gemini, wire)); }, "", "missing STOP");
}

TEST_CASE("Gemini stream: rejects a sole candidate with a nonzero index") {
    constexpr std::string_view wire =
        R"(data: {"candidates":[{"index":1,"finishReason":"STOP","content":{"parts":[{"text":"Other candidate"}]}}]})"
        "\n\n";

    mini_test::expect_throws<MalformedStream>(
        [wire] { static_cast<void>(decode_sse(Provider::Gemini, wire)); }, "", "wrong candidate");
}

TEST_CASE("Gemini stream: rejects a result cut short by the token limit") {
    constexpr std::string_view wire =
        R"(data: {"candidates":[{"finishReason":"MAX_TOKENS","content":{"parts":[{"text":"Partial"}]}}]})"
        "\n\n";

    const auto error = upstream_error_of(
        [wire] { static_cast<void>(decode_sse(Provider::Gemini, wire)); });

    expect_eq(error.code, "INCOMPLETE_RESPONSE", "token limit");
}

TEST_CASE("Gemini stream: reports a safety block before any candidate arrives") {
    constexpr std::string_view wire =
        R"(data: {"promptFeedback":{"blockReason":"SAFETY"}})"
        "\n\n";

    const auto error =
        upstream_error_of([wire] { static_cast<void>(decode_sse(Provider::Gemini, wire)); });

    expect_eq(error.code, "MODEL_REFUSAL", "prompt blocked");
}

TEST_CASE("Gemini stream: limits the cumulative size of accepted JSON events") {
    using verify::services::GeminiStreamAssembler;
    auto event = verify::test_support::parse(
        R"({"candidates":[{"index":0,"content":{"parts":[{"text":""}]}}]})");
    event.as_object().at("candidates").as_array().at(0).as_object()
        .at("content").as_object().at("parts").as_array().at(0).as_object()
        .at("text") = std::string(8'388'608, 'x');
    GeminiStreamAssembler assembler;
    assembler.consume(event);

    const auto error = upstream_error_of([&] { assembler.consume(event); });

    expect_eq(
        error.code, "RESPONSE_TOO_LARGE", "two individually small events exceed the limit");
}

TEST_CASE("Gemini stream: keeps the provider's raw error out of the public message") {
    constexpr std::string_view wire =
        R"(data: {"error":{"code":429,"message":"Private question","status":"RESOURCE_EXHAUSTED"}})"
        "\n\n";

    const auto error = upstream_error_of(
        [wire] { static_cast<void>(decode_sse(Provider::Gemini, wire)); });

    expect_eq(error.code, "STREAM_ERROR", "provider stream error");
    expect(
        std::string_view(error.what()).find("Private question") == std::string_view::npos,
        "raw provider message is private");
}

}  // namespace
