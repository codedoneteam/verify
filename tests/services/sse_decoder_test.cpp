#include "services/sse_decoder.hpp"

#include <cstdint>
#include <string>
#include <string_view>

#include "models/provider.hpp"
#include "models/usage.hpp"
#include "services/malformed_stream.hpp"
#include "services/upstream_error.hpp"
#include "support/json_builders.hpp"
#include "support/test.hpp"
#include "support/thrown.hpp"

namespace {

using mini_test::expect_eq;
using mini_test::expect_throws;
using verify::json::items;
using verify::json::member;
using verify::json::text_member;
using verify::json::Value;
using verify::models::Provider;
using verify::models::Usage;
using verify::services::decode_sse;
using verify::services::MalformedStream;
using verify::services::stream_usage;
using verify::services::UpstreamError;
using verify::test_support::parse;
using verify::test_support::upstream_error_of;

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

/// The error that a stream made of `event` alone raises.
UpstreamError error_of_event(Provider provider, const std::string& event) {
    const std::string wire = "data: " + event + "\n\n";
    return upstream_error_of([&] { static_cast<void>(decode_sse(provider, wire)); });
}

/// The message of the provider failure that a stream made of `event` alone reports.
std::string failure_message(Provider provider, const std::string& event) {
    return error_of_event(provider, event).what();
}

TEST_CASE("decode_sse: reads DeepSeek completion following server-side search") {
    constexpr std::string_view wire =
        "event: response.web_search_call.completed\n"
        R"(data: {"type":"response.web_search_call.completed","sequence_number":4})"
        "\n\n"
        "event: response.completed\n"
        R"(data: {"type":"response.completed","sequence_number":5,"response":{"status":"completed","output":[{"type":"web_search_call"},{"type":"message","content":[{"type":"output_text","text":"Critique"}]}],"usage":{"input_tokens":350,"output_tokens":39,"server_tool_use":{"tool_search":2,"tool_fetch":3}}}})"
        "\n\n";

    const Value response = decode_sse(Provider::DeepSeek, wire);
    const Usage usage = stream_usage(Provider::DeepSeek, wire);

    expect_eq(text_member(response, "status"), "completed", "status");
    expect_eq(items(member(response, "output")).size(), 2U, "complete output");
    expect_eq(usage.input_tokens, std::uint64_t{350}, "input tokens");
    expect_eq(usage.output_tokens, std::uint64_t{39}, "output tokens");
    expect_eq(usage.web_searches, std::uint64_t{2}, "successful searches");
}

TEST_CASE("decode_sse: rejects unfinished or failed DeepSeek streams") {
    expect_eq(
        upstream_code(Provider::DeepSeek, R"(data: {"type":"response.incomplete"})"),
        "INCOMPLETE_RESPONSE",
        "incomplete");
    expect_eq(
        upstream_code(Provider::DeepSeek, R"(data: {"type":"response.failed"})"),
        "STREAM_ERROR",
        "failed");
    expect_throws<MalformedStream>(
        [] {
            static_cast<void>(decode_sse(
                Provider::DeepSeek,
                R"(data: {"type":"response.output_text.delta","delta":"part"})"));
        },
        "Invalid or incomplete upstream SSE stream",
        "stream ended without a terminal event");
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

TEST_CASE("decode_sse: names the kind of failure the provider reports") {
    struct Case {
        const char* label;
        Provider provider;
        const char* event;
        const char* message;
    };
    const Case cases[] = {
        {"Claude error type",
         Provider::Claude,
         R"({"type":"error","error":{"type":"overloaded_error","message":"Overloaded"}})",
         "Provider stream reported failure: overloaded_error"},
        {"OpenAI error code",
         Provider::OpenAI,
         R"({"type":"error","code":"rate_limit_exceeded","message":"Slow down"})",
         "Provider stream reported failure: rate_limit_exceeded"},
        {"OpenAI failed response",
         Provider::OpenAI,
         R"({"type":"response.failed","response":{"error":{"code":"server_error","message":"x"}}})",
         "Provider stream reported failure: server_error"},
        {"kind with digits",
         Provider::Claude,
         R"({"type":"error","error":{"type":"error_529"}})",
         "Provider stream reported failure: error_529"},
    };

    for (const Case& test : cases) {
        expect_eq(failure_message(test.provider, test.event), test.message, test.label);
    }
}

TEST_CASE("decode_sse: keeps the text of a provider failure out of the message") {
    struct Case {
        const char* label;
        Provider provider;
        const char* event;
    };
    const Case cases[] = {
        {"message without a kind",
         Provider::Claude,
         R"({"type":"error","error":{"message":"SECRET question text"}})"},
        {"kind with capitals and spaces",
         Provider::Claude,
         R"({"type":"error","error":{"type":"Overloaded: SECRET"}})"},
        {"kind with capitals only",
         Provider::Claude,
         R"({"type":"error","error":{"type":"OverloadedError"}})"},
        {"kind with a space",
         Provider::Claude,
         R"({"type":"error","error":{"type":"over loaded"}})"},
        {"kind with a colon",
         Provider::Claude,
         R"({"type":"error","error":{"type":"over:loaded"}})"},
        {"kind with a hyphen",
         Provider::Claude,
         R"({"type":"error","error":{"type":"over-loaded"}})"},
        {"kind that is not text", Provider::Claude, R"({"type":"error","error":{"type":503}})"},
        {"empty kind", Provider::Claude, R"({"type":"error","error":{"type":""}})"},
        {"OpenAI message only",
         Provider::OpenAI,
         R"({"type":"error","message":"SECRET question text"})"},
        {"OpenAI failed response without an error",
         Provider::OpenAI,
         R"({"type":"response.failed","response":{}})"},
    };

    for (const Case& test : cases) {
        expect_eq(
            failure_message(test.provider, test.event),
            "Provider stream reported failure or incomplete response",
            test.label);
    }
}

TEST_CASE("decode_sse: takes over a kind of failure of 40 characters but not of 41") {
    const auto event_of_kind = [](std::size_t length) {
        return R"({"type":"error","error":{"type":")" + std::string(length, 'a') + R"("}})";
    };

    expect_eq(
        failure_message(Provider::Claude, event_of_kind(40)),
        "Provider stream reported failure: " + std::string(40, 'a'),
        "40 characters");
    expect_eq(
        failure_message(Provider::Claude, event_of_kind(41)),
        "Provider stream reported failure or incomplete response",
        "41 characters");
}

TEST_CASE("decode_sse: keeps the type and the message of a failure, for the log file only") {
    struct Case {
        const char* label;
        Provider provider;
        const char* event;
        const char* type;
        const char* message;
    };
    const Case cases[] = {
        {"Claude",
         Provider::Claude,
         R"({"type":"error","error":{"type":"overloaded_error","message":"Overloaded"}})",
         "overloaded_error",
         "Overloaded"},
        {"OpenAI error event",
         Provider::OpenAI,
         R"({"type":"error","code":"rate_limit_exceeded","message":"Slow down"})",
         "rate_limit_exceeded",
         "Slow down"},
        {"OpenAI failed response",
         Provider::OpenAI,
         R"({"type":"response.failed","response":{"error":{"code":"server_error","message":"Oops"}}})",
         "server_error",
         "Oops"},
        {"a type that is not an identifier, as written",
         Provider::Claude,
         R"({"type":"error","error":{"type":"Bad Type","message":"m"}})",
         "Bad Type",
         "m"},
        {"nothing named", Provider::OpenAI, R"({"type":"error"})", "", ""},
    };

    for (const Case& test : cases) {
        const UpstreamError error = error_of_event(test.provider, test.event);

        expect_eq(error.provider_error_type, test.type, test.label);
        expect_eq(error.provider_message, test.message, test.label);
    }
}

TEST_CASE("decode_sse: keeps at most 4096 bytes of the message of a failure") {
    const std::string event = R"({"type":"error","error":{"type":"api_error","message":")" +
                              std::string(5000, 'm') + R"("}})";

    expect_eq(
        error_of_event(Provider::Claude, event).provider_message,
        std::string(4096, 'm'),
        "the message");
}

TEST_CASE("decode_sse: a failure event in the middle of a stream wins over the rest") {
    const std::string wire =
        std::string(kOpenAiCompleted) + "\n\n" + "data: {\"type\":\"error\"}\n\n";

    expect_eq(upstream_code(Provider::OpenAI, wire), "STREAM_ERROR", "code");
}

/// The start of a Claude stream that has told its input and the one output token it begins with.
constexpr const char* kClaudeStart =
    R"(data: {"type":"message_start","message":{"content":[],"usage":{"input_tokens":25,"output_tokens":1}}}

)";

constexpr const char* kSearchBlockStart =
    R"(data: {"type":"content_block_start","index":0,"content_block":{"type":"server_tool_use","id":"s1","name":"web_search","input":{}}}

)";

TEST_CASE("stream_usage: reads the usage of a Claude stream that completed") {
    const Usage usage = stream_usage(Provider::Claude, kClaudeWire);

    expect_eq(usage.input_tokens, std::uint64_t{9}, "input tokens");
    expect_eq(usage.output_tokens, std::uint64_t{7}, "output tokens");
    expect_eq(usage.web_searches, std::uint64_t{1}, "web searches");
}

TEST_CASE("stream_usage: reads what a Claude stream that broke off had told") {
    const std::string wire = std::string(kClaudeStart) + kSearchBlockStart;

    const Usage usage = stream_usage(Provider::Claude, wire);

    expect_eq(usage.input_tokens, std::uint64_t{25}, "input tokens");
    expect_eq(usage.output_tokens, std::uint64_t{1}, "the one output token of the start");
    expect_eq(usage.web_searches, std::uint64_t{1}, "the search that was asked for");
}

TEST_CASE("stream_usage: reads the usage of a Claude stream that ended in an error event") {
    const std::string wire =
        std::string(kClaudeStart) +
        R"(data: {"type":"error","error":{"type":"overloaded_error","message":"Overloaded"}}

)";

    const Usage usage = stream_usage(Provider::Claude, wire);

    expect_eq(usage.input_tokens, std::uint64_t{25}, "input tokens");
    expect_eq(usage.output_tokens, std::uint64_t{1}, "output tokens");
}

TEST_CASE("stream_usage: takes the output tokens of the last Claude report") {
    const std::string wire =
        std::string(kClaudeStart) +
        R"(data: {"type":"message_delta","delta":{},"usage":{"output_tokens":300}}

data: {"type":"message_delta","delta":{},"usage":{"output_tokens":900}}

)";

    expect_eq(stream_usage(Provider::Claude, wire).output_tokens, std::uint64_t{900}, "output");
}

TEST_CASE("stream_usage: counts the searches the model asked for when none was reported") {
    const std::string wire = std::string(kClaudeStart) + kSearchBlockStart +
                             R"(data: {"type":"content_block_stop","index":0}

data: {"type":"content_block_start","index":1,"content_block":{"type":"server_tool_use","id":"s2","name":"web_search","input":{}}}

data: {"type":"content_block_start","index":2,"content_block":{"type":"server_tool_use","id":"f1","name":"web_fetch","input":{}}}

)";

    expect_eq(
        stream_usage(Provider::Claude, wire).web_searches,
        std::uint64_t{2},
        "two searches, and the fetch is not one");
}

TEST_CASE("stream_usage: takes the larger of the searches reported and the searches asked for") {
    const std::string reported_more =
        std::string(kClaudeStart) + kSearchBlockStart +
        R"(data: {"type":"message_delta","delta":{},"usage":{"server_tool_use":{"web_search_requests":3}}}

)";

    expect_eq(
        stream_usage(Provider::Claude, reported_more).web_searches,
        std::uint64_t{3},
        "reported 3, asked for 1");
}

TEST_CASE("stream_usage: stops reading a Claude stream at the first event that does not belong") {
    const std::string wire =
        std::string(kClaudeStart) +
        R"(data: {"type":"content_block_delta","index":5,"delta":{"type":"text_delta","text":"x"}}

data: {"type":"message_delta","delta":{},"usage":{"output_tokens":999}}

)";

    const Usage usage = stream_usage(Provider::Claude, wire);

    expect_eq(usage.input_tokens, std::uint64_t{25}, "what came before is kept");
    expect_eq(usage.output_tokens, std::uint64_t{1}, "what came after is not");
}

TEST_CASE("stream_usage: skips lines that are not JSON objects") {
    const std::string wire =
        "data: not json\n\ndata: [1,2]\n\ndata: [DONE]\n\n" + std::string(kClaudeStart);

    expect_eq(stream_usage(Provider::Claude, wire).input_tokens, std::uint64_t{25}, "input");
}

TEST_CASE("stream_usage: reads the usage of an OpenAI response that completed") {
    const std::string wire =
        R"(data: {"type":"response.created","response":{"status":"in_progress","usage":null}}

data: {"type":"response.completed","response":{"status":"completed","usage":{"input_tokens":50,"output_tokens":7}}}

)";

    const Usage usage = stream_usage(Provider::OpenAI, wire);

    expect_eq(usage.input_tokens, std::uint64_t{50}, "input tokens");
    expect_eq(usage.output_tokens, std::uint64_t{7}, "output tokens");
    expect_eq(usage.web_searches, std::uint64_t{0}, "web searches");
}

TEST_CASE("stream_usage: reads the usage that an incomplete or failed OpenAI response spent") {
    const char* const events[] = {
        R"({"type":"response.incomplete","response":{"status":"incomplete","incomplete_details":{"reason":"max_output_tokens"},"usage":{"input_tokens":1200,"output_tokens":128000}}})",
        R"({"type":"response.failed","response":{"status":"failed","error":{"code":"server_error"},"usage":{"input_tokens":1200,"output_tokens":128000}}})",
    };

    for (const char* event : events) {
        const Usage usage = stream_usage(Provider::OpenAI, std::string("data: ") + event + "\n\n");

        expect_eq(usage.input_tokens, std::uint64_t{1200}, event);
        expect_eq(usage.output_tokens, std::uint64_t{128000}, event);
    }
}

TEST_CASE(
    "stream_usage: keeps the usage that an OpenAI response reported when later events have none") {
    const std::string wire =
        R"(data: {"type":"response.completed","response":{"status":"completed","usage":{"input_tokens":50,"output_tokens":7}}}

data: {"type":"response.done","response":{"usage":null}}

)";

    const Usage usage = stream_usage(Provider::OpenAI, wire);

    expect_eq(usage.input_tokens, std::uint64_t{50}, "input tokens");
    expect_eq(usage.output_tokens, std::uint64_t{7}, "output tokens");
}

TEST_CASE("stream_usage: has nothing for an OpenAI stream that never reported any") {
    const std::string wire =
        R"(data: {"type":"response.created","response":{"status":"in_progress","usage":null}}

data: {"type":"response.output_text.delta","delta":"Hello"}

)";

    expect_eq(stream_usage(Provider::OpenAI, wire).empty(), true, "no usage");
}

TEST_CASE("stream_usage: has nothing for a wire that says nothing") {
    for (const Provider provider : {Provider::Claude, Provider::OpenAI}) {
        expect_eq(stream_usage(provider, "").empty(), true, "empty wire");
        expect_eq(stream_usage(provider, "garbage\n\n").empty(), true, "garbage");
        expect_eq(stream_usage(provider, "data: {}\n\n").empty(), true, "an empty event");
    }
}

TEST_CASE("stream_usage: promises not to throw") {
    static_assert(noexcept(stream_usage(Provider::Claude, std::string_view())));
}

}  // namespace
