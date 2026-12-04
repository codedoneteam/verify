#include "services/sse_decoder.hpp"

#include <string>
#include <string_view>

#include "models/provider.hpp"
#include "services/malformed_stream.hpp"
#include "services/upstream_error.hpp"
#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using mini_test::expect_throws;
using verify::json::items;
using verify::json::member;
using verify::json::text_member;
using verify::json::Value;
using verify::models::Provider;
using verify::services::decode_sse;
using verify::services::MalformedStream;
using verify::services::UpstreamError;
using verify::test_support::parse;

/// A streamed Claude response: thinking with a signature, a server tool call whose input arrives
/// in pieces, an empty tool result, and a text with a citation; the turn is paused.
constexpr const char* kClaudeWire =
    R"(data: {"type":"message_start","message":{"content":[],"usage":{"input_tokens":9},"stop_reason":null}}

data: {"type":"content_block_start","index":0,"content_block":{"type":"thinking","thinking":"","signature":""}}

data: {"type":"content_block_delta","index":0,"delta":{"type":"thinking_delta","thinking":"internal"}}

data: {"type":"content_block_delta","index":0,"delta":{"type":"signature_delta","signature":"sig"}}

data: {"type":"content_block_stop","index":0}

data: {"type":"content_block_start","index":1,"content_block":{"type":"server_tool_use","id":"s1","name":"web_search","input":{}}}

data: {"type":"content_block_delta","index":1,"delta":{"type":"input_json_delta","partial_json":"{\"query\":"}}

data: {"type":"content_block_delta","index":1,"delta":{"type":"input_json_delta","partial_json":"\"test\"}"}}

data: {"type":"content_block_stop","index":1}

data: {"type":"content_block_start","index":2,"content_block":{"type":"web_search_tool_result","tool_use_id":"s1","content":[]}}

data: {"type":"content_block_stop","index":2}

data: {"type":"content_block_start","index":3,"content_block":{"type":"text","text":"","citations":null}}

data: {"type":"content_block_delta","index":3,"delta":{"type":"text_delta","text":"Hello"}}

data: {"type":"content_block_delta","index":3,"delta":{"type":"citations_delta","citation":{"type":"web_search_result_location","url":"https://example.org/facts","cited_text":"fact"}}}

data: {"type":"content_block_stop","index":3}

data: {"type":"message_delta","delta":{"stop_reason":"pause_turn"},"usage":{"server_tool_use":{"web_search_requests":1},"output_tokens":7}}

data: {"type":"message_stop"}

)";

constexpr const char* kOpenAiCompleted =
    R"(data: {"type":"response.completed","response":{"status":"completed"}})";

/// The code of the UpstreamError that decoding `wire` throws; empty when it throws nothing else.
std::string upstream_code(Provider provider, std::string_view wire) {
    try {
        static_cast<void>(decode_sse(provider, wire));
    } catch (const UpstreamError& error) {
        return error.code;
    }
    return {};
}

TEST_CASE("decode_sse: assembles a Claude message from its events") {
    const Value message = decode_sse(Provider::Claude, kClaudeWire);

    const auto& blocks = items(member(message, "content"));
    expect_eq(blocks.size(), 4U, "blocks");
    expect_eq(text_member(blocks[0], "thinking"), "internal", "thinking");
    expect_eq(text_member(blocks[0], "signature"), "sig", "signature of the thinking");
    expect_eq(member(blocks[1], "input"), parse(R"({"query":"test"})"), "tool input from pieces");
    expect_eq(text_member(blocks[3], "text"), "Hello", "text");
    expect_eq(items(member(blocks[3], "citations")).size(), 1U, "citations");
    expect_eq(text_member(message, "stop_reason"), "pause_turn", "stop reason");
}

TEST_CASE("decode_sse: merges the usage of a Claude stream") {
    const Value message = decode_sse(Provider::Claude, kClaudeWire);

    expect_eq(
        member(message, "usage"),
        parse(
            R"({"input_tokens":9,"server_tool_use":{"web_search_requests":1},"output_tokens":7})"),
        "usage");
}

TEST_CASE("decode_sse: reads an OpenAI stream with CRLF line ends") {
    const Value response = decode_sse(Provider::OpenAI, std::string(kOpenAiCompleted) + "\r\n\r\n");

    expect_eq(response, parse(R"({"status":"completed"})"), "response");
}

TEST_CASE("decode_sse: separates events at CRLF blank lines as well") {
    const std::string wire = "data: {\"type\":\"response.created\"}\r\n\r\n" +
                             std::string(kOpenAiCompleted) + "\r\n\r\n";

    expect_eq(decode_sse(Provider::OpenAI, wire), parse(R"({"status":"completed"})"), "response");
}

TEST_CASE(
    "decode_sse: joins data lines with a newline, which JSON does not allow inside a string") {
    expect_throws<MalformedStream>(
        [] {
            static_cast<void>(decode_sse(
                Provider::OpenAI,
                "data: {\"type\":\"response.completed\",\"response\":{\"text\":\"ab\ndata: "
                "cd\"}}\n\n"));
        },
        "Invalid or incomplete",
        "string split over two data lines");
}

TEST_CASE("decode_sse: joins the data lines of one event with a newline") {
    const Value response = decode_sse(
        Provider::OpenAI,
        "data: {\"type\":\"response.completed\",\ndata: \"response\":{\"n\":1}}\n\n");

    expect_eq(response, parse(R"({"n":1})"), "response");
}

TEST_CASE("decode_sse: reads an event at the end of the wire without a closing blank line") {
    const Value response = decode_sse(Provider::OpenAI, kOpenAiCompleted);

    expect_eq(response, parse(R"({"status":"completed"})"), "response");
}

TEST_CASE("decode_sse: accepts data without the space after the colon") {
    const Value response = decode_sse(
        Provider::OpenAI,
        R"(data:{"type":"response.completed","response":{"status":"completed"}})");

    expect_eq(response, parse(R"({"status":"completed"})"), "response");
}

TEST_CASE("decode_sse: ignores comments, other fields and the [DONE] marker") {
    const std::string wire =
        ": keep-alive\n"
        "event: response.completed\n"
        "id: 7\n" +
        std::string(kOpenAiCompleted) +
        "\n\n"
        "data: [DONE]\n\n";

    expect_eq(decode_sse(Provider::OpenAI, wire), parse(R"({"status":"completed"})"), "response");
}

TEST_CASE("decode_sse: ignores OpenAI events other than the completed response") {
    const std::string wire =
        std::string(R"(data: {"type":"response.created","response":{"status":"in_progress"}})") +
        "\n\n" + kOpenAiCompleted + "\n\n";

    expect_eq(decode_sse(Provider::OpenAI, wire), parse(R"({"status":"completed"})"), "response");
}

TEST_CASE("decode_sse: refuses a stream that is truncated, empty or not JSON") {
    struct Case {
        const char* label;
        Provider provider;
        std::string wire;
    };
    const std::string claude = kClaudeWire;
    const Case cases[] = {
        {"Claude cut before message_stop",
         Provider::Claude,
         claude.substr(0, claude.find("data: {\"type\":\"message_stop"))},
        {"Claude empty", Provider::Claude, ""},
        {"OpenAI empty", Provider::OpenAI, ""},
        {"OpenAI without completion",
         Provider::OpenAI,
         "data: {\"type\":\"response.created\"}\n\n"},
        {"data that is not JSON", Provider::Claude, "data: {not json\n\n"},
        {"event that is not an object", Provider::OpenAI, "data: [1]\n\n"},
        {"OpenAI completed twice",
         Provider::OpenAI,
         std::string(kOpenAiCompleted) + "\n\n" + kOpenAiCompleted + "\n\n"},
        {"OpenAI completion without a response",
         Provider::OpenAI,
         "data: {\"type\":\"response.completed\"}\n\n"},
    };

    for (const Case& test : cases) {
        expect_throws<MalformedStream>(
            [&] { static_cast<void>(decode_sse(test.provider, test.wire)); },
            "Invalid or incomplete upstream SSE stream",
            test.label);
    }
}

TEST_CASE("decode_sse: reports a failure event of the stream as a provider failure") {
    struct Case {
        const char* label;
        Provider provider;
        const char* event;
        const char* code;
    };
    const Case cases[] = {
        {"Claude error",
         Provider::Claude,
         R"({"type":"error","error":{"type":"overloaded_error"}})",
         "STREAM_ERROR"},
        {"OpenAI error", Provider::OpenAI, R"({"type":"error"})", "STREAM_ERROR"},
        {"OpenAI failed", Provider::OpenAI, R"({"type":"response.failed"})", "STREAM_ERROR"},
        {"OpenAI incomplete",
         Provider::OpenAI,
         R"({"type":"response.incomplete"})",
         "INCOMPLETE_RESPONSE"},
    };

    for (const Case& test : cases) {
        const std::string wire = std::string("data: ") + test.event + "\n\n";

        expect_eq(upstream_code(test.provider, wire), test.code, test.label);
    }
}

TEST_CASE("decode_sse: a failure event in the middle of a stream wins over the rest") {
    const std::string wire =
        std::string(kOpenAiCompleted) + "\n\n" + "data: {\"type\":\"error\"}\n\n";

    expect_eq(upstream_code(Provider::OpenAI, wire), "STREAM_ERROR", "code");
}

}  // namespace
