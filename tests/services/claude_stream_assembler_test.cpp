#include "services/claude_stream_assembler.hpp"

#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "models/usage.hpp"
#include "services/malformed_stream.hpp"
#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using mini_test::expect_throws;
using verify::json::member;
using verify::json::Value;
using verify::models::Usage;
using verify::services::ClaudeStreamAssembler;
using verify::services::MalformedStream;
using verify::test_support::parse;

constexpr const char* kStart =
    R"({"type":"message_start","message":{"content":[],"usage":{"input_tokens":9},"stop_reason":null}})";
constexpr const char* kTextBlock =
    R"({"type":"content_block_start","index":0,"content_block":{"type":"text","text":"","citations":null}})";
constexpr const char* kBlockStop = R"({"type":"content_block_stop","index":0})";
constexpr const char* kEndTurn =
    R"({"type":"message_delta","delta":{"stop_reason":"end_turn"},"usage":{"output_tokens":5}})";
constexpr const char* kStop = R"({"type":"message_stop"})";

void feed(ClaudeStreamAssembler& assembler, std::initializer_list<std::string_view> events) {
    for (const std::string_view event : events) {
        assembler.consume(parse(event));
    }
}

/// Feeds the events one by one; the sequence is meant to end in a refusal.
void feed_all(const std::vector<const char*>& events) {
    ClaudeStreamAssembler assembler;
    for (const char* event : events) {
        assembler.consume(parse(event));
    }
}

TEST_CASE("ClaudeStreamAssembler: finish returns the message with the blocks that were streamed") {
    ClaudeStreamAssembler assembler;

    feed(
        assembler,
        {kStart,
         kTextBlock,
         R"({"type":"content_block_delta","index":0,"delta":{"type":"text_delta","text":"Hel"}})",
         R"({"type":"content_block_delta","index":0,"delta":{"type":"text_delta","text":"lo"}})",
         kBlockStop,
         kEndTurn,
         kStop});

    expect_eq(
        assembler.finish(),
        parse(
            R"({"content":[{"type":"text","text":"Hello","citations":null}],)"
            R"("usage":{"input_tokens":9,"output_tokens":5},"stop_reason":"end_turn"})"),
        "message");
}

TEST_CASE("ClaudeStreamAssembler: consume ignores ping events and events of unknown kinds") {
    ClaudeStreamAssembler assembler;

    feed(
        assembler,
        {R"({"type":"ping"})",
         kStart,
         R"({"type":"future_event","anything":1})",
         kEndTurn,
         kStop,
         R"({"type":"ping"})"});

    expect_eq(member(assembler.finish(), "stop_reason"), Value("end_turn"), "stop reason");
}

TEST_CASE("ClaudeStreamAssembler: consume builds tool input from pieces of JSON") {
    ClaudeStreamAssembler assembler;

    feed(
        assembler,
        {kStart,
         R"({"type":"content_block_start","index":0,"content_block":{"type":"server_tool_use","id":"s","name":"web_search","input":{}}})",
         R"({"type":"content_block_delta","index":0,"delta":{"type":"input_json_delta","partial_json":"{\"query\":"}})",
         R"({"type":"content_block_delta","index":0,"delta":{"type":"input_json_delta","partial_json":"\"test\"}"}})",
         kBlockStop,
         kEndTurn,
         kStop});

    const Value message = assembler.finish();
    expect_eq(
        member(verify::json::items(member(message, "content")).at(0), "input"),
        parse(R"({"query":"test"})"),
        "input");
}

TEST_CASE("ClaudeStreamAssembler: consume collects citations, replacing a null list") {
    ClaudeStreamAssembler assembler;

    feed(
        assembler,
        {kStart,
         kTextBlock,
         R"({"type":"content_block_delta","index":0,"delta":{"type":"citations_delta","citation":{"url":"https://example.org/a"}}})",
         R"({"type":"content_block_delta","index":0,"delta":{"type":"citations_delta","citation":{"url":"https://example.org/b"}}})",
         kBlockStop,
         kEndTurn,
         kStop});

    const Value message = assembler.finish();
    expect_eq(
        member(verify::json::items(member(message, "content")).at(0), "citations"),
        parse(R"([{"url":"https://example.org/a"},{"url":"https://example.org/b"}])"),
        "citations");
}

TEST_CASE("ClaudeStreamAssembler: consume takes the signature and thinking pieces as they come") {
    ClaudeStreamAssembler assembler;

    feed(
        assembler,
        {kStart,
         R"({"type":"content_block_start","index":0,"content_block":{"type":"thinking","thinking":"","signature":""}})",
         R"({"type":"content_block_delta","index":0,"delta":{"type":"thinking_delta","thinking":"a"}})",
         R"({"type":"content_block_delta","index":0,"delta":{"type":"thinking_delta","thinking":"b"}})",
         R"({"type":"content_block_delta","index":0,"delta":{"type":"signature_delta","signature":"s1"}})",
         R"({"type":"content_block_delta","index":0,"delta":{"type":"signature_delta","signature":"s2"}})",
         kBlockStop,
         kEndTurn,
         kStop});

    const Value block = verify::json::items(member(assembler.finish(), "content")).at(0);
    expect_eq(verify::json::text_member(block, "thinking"), "ab", "thinking");
    expect_eq(verify::json::text_member(block, "signature"), "s1s2", "signature");
}

TEST_CASE("ClaudeStreamAssembler: consume replaces later usage numbers and merges tool counters") {
    ClaudeStreamAssembler assembler;

    feed(
        assembler,
        {kStart,
         R"({"type":"message_delta","delta":{},"usage":{"input_tokens":12,"server_tool_use":{"web_search_requests":1}}})",
         R"({"type":"message_delta","delta":{"stop_reason":"end_turn"},"usage":{"output_tokens":5,"server_tool_use":{"web_fetch_requests":2}}})",
         kStop});

    expect_eq(
        member(assembler.finish(), "usage"),
        parse(
            R"({"input_tokens":12,"server_tool_use":{"web_search_requests":1,"web_fetch_requests":2},)"
            R"("output_tokens":5})"),
        "usage");
}

constexpr const char* kSearchStart =
    R"({"type":"content_block_start","index":0,"content_block":{"type":"server_tool_use","id":"s1","name":"web_search","input":{}}})";

TEST_CASE("ClaudeStreamAssembler: usage is zero before the stream has said anything") {
    const ClaudeStreamAssembler assembler;

    expect_eq(assembler.usage().empty(), true, "no usage");
}

TEST_CASE("ClaudeStreamAssembler: usage tells what the events so far report") {
    ClaudeStreamAssembler assembler;

    feed(assembler, {kStart});

    const Usage after_start = assembler.usage();
    expect_eq(after_start.input_tokens, std::uint64_t{9}, "input tokens after the start");
    expect_eq(after_start.output_tokens, std::uint64_t{0}, "no output tokens yet");

    feed(assembler, {kEndTurn});

    const Usage after_delta = assembler.usage();
    expect_eq(after_delta.input_tokens, std::uint64_t{9}, "input tokens after the delta");
    expect_eq(after_delta.output_tokens, std::uint64_t{5}, "output tokens after the delta");
}

TEST_CASE("ClaudeStreamAssembler: usage counts the web searches the model has asked for") {
    ClaudeStreamAssembler assembler;

    feed(assembler, {kStart, kSearchStart});

    expect_eq(assembler.usage().web_searches, std::uint64_t{1}, "searches asked");
}

TEST_CASE("ClaudeStreamAssembler: usage does not count other tools as searches") {
    ClaudeStreamAssembler assembler;

    feed(
        assembler,
        {kStart,
         R"({"type":"content_block_start","index":0,"content_block":{"type":"server_tool_use","id":"f1","name":"web_fetch","input":{}}})",
         R"({"type":"content_block_start","index":1,"content_block":{"type":"web_search_tool_result","tool_use_id":"s1","content":[]}})"});

    expect_eq(assembler.usage().web_searches, std::uint64_t{0}, "no search");
}

TEST_CASE("ClaudeStreamAssembler: usage counts only the tool calls of the server as searches") {
    ClaudeStreamAssembler assembler;

    feed(
        assembler,
        {kStart,
         R"({"type":"content_block_start","index":0,"content_block":{"type":"tool_use","id":"c1","name":"web_search","input":{}}})"});

    expect_eq(assembler.usage().web_searches, std::uint64_t{0}, "no search");
}

TEST_CASE("ClaudeStreamAssembler: usage takes the larger of the searches reported and asked for") {
    ClaudeStreamAssembler assembler;

    feed(
        assembler,
        {kStart,
         kSearchStart,
         R"({"type":"message_delta","delta":{},"usage":{"server_tool_use":{"web_search_requests":4}}})"});

    expect_eq(assembler.usage().web_searches, std::uint64_t{4}, "reported 4, asked for 1");
}

TEST_CASE("ClaudeStreamAssembler: consume keeps the container that a message delta names") {
    ClaudeStreamAssembler assembler;

    feed(
        assembler,
        {kStart,
         R"({"type":"message_delta","delta":{"stop_reason":"pause_turn"},"container":{"id":"c-1"}})",
         kStop});

    expect_eq(member(assembler.finish(), "container"), parse(R"({"id":"c-1"})"), "container");
}

TEST_CASE("ClaudeStreamAssembler: consume refuses events that arrive out of order") {
    struct Case {
        const char* label;
        std::vector<const char*> events;
    };
    const Case cases[] = {
        {"block before the message starts", {kTextBlock}},
        {"message delta before the message starts", {kEndTurn}},
        {"message started twice", {kStart, kStart}},
        {"message start without a message", {R"({"type":"message_start"})"}},
        {"message stop before the message starts", {kStop}},
        {"delta for a block that never started",
         {kStart,
          R"({"type":"content_block_delta","index":0,"delta":{"type":"text_delta","text":"x"}})"}},
        {"stop of a block that never started", {kStart, kBlockStop}},
        {"stop of a block twice", {kStart, kTextBlock, kBlockStop, kBlockStop}},
        {"second block with the index of the first", {kStart, kTextBlock, kTextBlock}},
        {"delta after the block stopped",
         {kStart,
          kTextBlock,
          kBlockStop,
          R"({"type":"content_block_delta","index":0,"delta":{"type":"text_delta","text":"x"}})"}},
    };

    for (const Case& test : cases) {
        expect_throws<MalformedStream>(
            [&] { feed_all(test.events); }, "Invalid or incomplete", test.label);
    }
}

TEST_CASE("ClaudeStreamAssembler: consume refuses any event but a ping after message_stop") {
    const char* const late_events[] = {
        kStart, kTextBlock, kEndTurn, kStop, R"({"type":"future_event"})"};

    for (const char* late : late_events) {
        expect_throws<MalformedStream>(
            [&] { feed_all({kStart, kEndTurn, kStop, late}); }, "Invalid or incomplete", late);
    }
}

TEST_CASE("ClaudeStreamAssembler: consume refuses a block index that is not the next one") {
    const char* const indexes[] = {"1", "-1", "100001", "1.0", "\"0\"", "null"};

    for (const char* index : indexes) {
        const std::string event = std::string(R"({"type":"content_block_start","index":)") + index +
                                  R"(,"content_block":{"type":"text","text":""}})";

        expect_throws<MalformedStream>(
            [&] { feed_all({kStart, event.c_str()}); }, "Invalid or incomplete", index);
    }
}

TEST_CASE("ClaudeStreamAssembler: consume accepts blocks up to index 100000 and no further") {
    ClaudeStreamAssembler assembler;
    assembler.consume(parse(kStart));
    const auto start_block = [&assembler](int index) {
        assembler.consume(parse(
            R"({"type":"content_block_start","index":)" + std::to_string(index) +
            R"(,"content_block":{"type":"text","text":""}})"));
    };
    for (int index = 0; index <= 100000; ++index) {
        start_block(index);
    }

    expect_throws<MalformedStream>(
        [&] { start_block(100001); }, "Invalid or incomplete", "index 100001");
}

TEST_CASE("ClaudeStreamAssembler: consume refuses a block that is not an object") {
    expect_throws<MalformedStream>(
        [] {
            feed_all(
                {kStart, R"({"type":"content_block_start","index":0,"content_block":"text"})"});
        },
        "Invalid or incomplete",
        "block as text");
}

TEST_CASE("ClaudeStreamAssembler: consume refuses a delta it does not know") {
    expect_throws<MalformedStream>(
        [] {
            feed_all(
                {kStart,
                 kTextBlock,
                 R"({"type":"content_block_delta","index":0,"delta":{"type":"future_delta"}})"});
        },
        "Invalid or incomplete",
        "unknown delta");
}

TEST_CASE("ClaudeStreamAssembler: consume refuses a text delta that is not text") {
    expect_throws<MalformedStream>(
        [] {
            feed_all(
                {kStart,
                 kTextBlock,
                 R"({"type":"content_block_delta","index":0,"delta":{"type":"text_delta","text":5}})"});
        },
        "Invalid or incomplete",
        "number as text");
}

TEST_CASE(
    "ClaudeStreamAssembler: consume refuses a text delta for a block whose text is not text") {
    expect_throws<MalformedStream>(
        [] {
            feed_all(
                {kStart,
                 R"({"type":"content_block_start","index":0,"content_block":{"type":"text","text":5}})",
                 R"({"type":"content_block_delta","index":0,"delta":{"type":"text_delta","text":"x"}})"});
        },
        "Invalid or incomplete",
        "block text is a number");
}

TEST_CASE("ClaudeStreamAssembler: consume refuses tool input that is not a JSON object") {
    struct Case {
        const char* label;
        const char* pieces;
    };
    const Case cases[] = {
        {"truncated JSON", R"("{\"query\":")"},
        {"number", R"("5")"},
        {"array", R"("[1]")"},
        {"empty", R"("")"},
    };

    for (const Case& test : cases) {
        const std::string delta =
            std::string(
                R"({"type":"content_block_delta","index":0,"delta":{"type":"input_json_delta","partial_json":)") +
            test.pieces + "}}";

        expect_throws<MalformedStream>(
            [&] {
                feed_all(
                    {kStart,
                     R"({"type":"content_block_start","index":0,"content_block":{"type":"server_tool_use","input":{}}})",
                     delta.c_str(),
                     kBlockStop});
            },
            "Invalid or incomplete",
            test.label);
    }
}

TEST_CASE("ClaudeStreamAssembler: consume refuses a citation that is not an object") {
    expect_throws<MalformedStream>(
        [] {
            feed_all(
                {kStart,
                 kTextBlock,
                 R"({"type":"content_block_delta","index":0,"delta":{"type":"citations_delta","citation":"x"}})"});
        },
        "Invalid or incomplete",
        "citation as text");
}

TEST_CASE(
    "ClaudeStreamAssembler: consume refuses message_stop while a block is open or no reason is "
    "set") {
    struct Case {
        const char* label;
        std::vector<const char*> events;
    };
    const Case cases[] = {
        {"a block is still open", {kStart, kTextBlock, kEndTurn, kStop}},
        {"no stop reason", {kStart, kStop}},
        {"empty stop reason",
         {kStart, R"({"type":"message_delta","delta":{"stop_reason":""}})", kStop}},
        {"stop reason not text",
         {kStart, R"({"type":"message_delta","delta":{"stop_reason":5}})", kStop}},
    };

    for (const Case& test : cases) {
        expect_throws<MalformedStream>(
            [&] { feed_all(test.events); }, "Invalid or incomplete", test.label);
    }
}

TEST_CASE("ClaudeStreamAssembler: consume refuses a message delta that is not an object") {
    expect_throws<MalformedStream>(
        [] { feed_all({kStart, R"({"type":"message_delta","delta":"x"})"}); },
        "Invalid or incomplete",
        "delta as text");
}

TEST_CASE("ClaudeStreamAssembler: finish refuses a stream that did not reach message_stop") {
    ClaudeStreamAssembler assembler;
    feed(assembler, {kStart, kTextBlock, kBlockStop, kEndTurn});

    expect_throws<MalformedStream>(
        [&] { static_cast<void>(assembler.finish()); }, "Invalid or incomplete", "no message_stop");
}

}  // namespace
