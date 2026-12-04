#include "services/fable_stage.hpp"

#include <chrono>
#include <string>

#include "models/config.hpp"
#include "models/stage.hpp"
#include "services/evidence_registry.hpp"
#include "support/cerr_capture.hpp"
#include "support/fake_post.hpp"
#include "support/json_builders.hpp"
#include "support/provider_replies.hpp"
#include "support/request_inspection.hpp"
#include "support/test.hpp"
#include "support/test_config.hpp"
#include "support/thrown.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_contains;
using mini_test::expect_eq;
using verify::json::items;
using verify::json::member;
using verify::json::Object;
using verify::json::text_member;
using verify::json::Value;
using verify::models::Config;
using verify::models::Stage;
using verify::services::EvidenceRegistry;
using verify::services::FableStage;
using verify::services::PostRequest;
using verify::test_support::body_of;
using verify::test_support::CerrCapture;
using verify::test_support::fable_input_of;
using verify::test_support::fable_reply;
using verify::test_support::failure_of;
using verify::test_support::FakePost;
using verify::test_support::header_value;
using verify::test_support::make_config;
using verify::test_support::parse;
using verify::test_support::paused_reply;
using verify::test_support::upstream_error_of;
using verify::test_support::with_block;
using verify::test_support::with_stop_reason;

Object question_input() {
    return {
        {"question", "Question"}, {"context", verify::json::Array{}}, {"context_complete", true}};
}

TEST_CASE("FableStage: run posts to the Anthropic Messages endpoint with the key and the version") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply());
    EvidenceRegistry evidence;

    static_cast<void>(FableStage(make_config(), post.function())
                          .run(Stage::Research, "SYSTEM", question_input(), evidence));

    const PostRequest request = post.requests().at(0);
    expect_eq(request.url, "https://api.anthropic.com/v1/messages", "url");
    expect_eq(
        static_cast<int>(request.provider),
        static_cast<int>(verify::models::Provider::Claude),
        "provider");
    expect_eq(header_value(request, "x-api-key"), "test-anthropic-key", "key");
    expect_eq(header_value(request, "anthropic-version"), "2023-06-01", "version");
    expect_eq(header_value(request, "Content-Type"), "application/json", "content type");
}

TEST_CASE("FableStage: run asks for a streamed answer at maximum effort and the largest output") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply());
    EvidenceRegistry evidence;

    static_cast<void>(FableStage(make_config(), post.function())
                          .run(Stage::Research, "SYSTEM", question_input(), evidence));

    const Value body = body_of(post.requests().at(0));
    expect_eq(text_member(body, "model"), "claude-fable-5-2", "model");
    expect_eq(member(body, "max_tokens"), Value(128000), "max_tokens");
    expect_eq(member(body, "stream"), Value(true), "stream");
    expect_eq(member(body, "output_config"), parse(R"({"effort":"max"})"), "output_config");
    expect_eq(text_member(body, "system"), "SYSTEM", "system prompt");
}

TEST_CASE("FableStage: run offers the native search and fetch tools without a usage cap") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply());
    EvidenceRegistry evidence;

    static_cast<void>(FableStage(make_config(), post.function())
                          .run(Stage::Research, "SYSTEM", question_input(), evidence));

    expect_eq(
        member(body_of(post.requests().at(0)), "tools"),
        parse(
            R"([{"type":"web_search_20260318","name":"web_search","response_inclusion":"full"},)"
            R"({"type":"web_fetch_20260318","name":"web_fetch","citations":{"enabled":true},"response_inclusion":"full"}])"),
        "tools");
}

TEST_CASE("FableStage: run asks for full tool results only from the tool versions that know how") {
    struct Case {
        const char* search_tool;
        const char* fetch_tool;
        bool search_full;
        bool fetch_full;
    };
    const Case cases[] = {
        {"web_search_20250305", "web_fetch_20250910", false, false},
        {"web_search_20260317", "web_fetch_20260317", false, false},
        {"web_search_20260318", "web_fetch_20260318", true, true},
        {"web_search_20270101", "web_fetch_20250910", true, false},
    };

    for (const Case& test : cases) {
        const CerrCapture quiet;
        FakePost post;
        post.reply(fable_reply());
        Config config = make_config();
        config.search_tool = test.search_tool;
        config.fetch_tool = test.fetch_tool;
        EvidenceRegistry evidence;

        static_cast<void>(FableStage(config, post.function())
                              .run(Stage::Research, "SYSTEM", question_input(), evidence));

        const Value tools = member(body_of(post.requests().at(0)), "tools");
        const std::string label = std::string(test.search_tool) + " / " + test.fetch_tool;
        expect_eq(
            items(tools).at(0).as_object().contains("response_inclusion"),
            test.search_full,
            label + " search");
        expect_eq(
            items(tools).at(1).as_object().contains("response_inclusion"),
            test.fetch_full,
            label + " fetch");
    }
}

TEST_CASE("FableStage: run hands the input document over as the only user message") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply());
    EvidenceRegistry evidence;
    const Object input = question_input();

    static_cast<void>(
        FableStage(make_config(), post.function()).run(Stage::Research, "SYSTEM", input, evidence));

    const PostRequest request = post.requests().at(0);
    const Value messages = member(body_of(request), "messages");
    expect_eq(items(messages).size(), 1U, "messages");
    expect_eq(text_member(items(messages).at(0), "role"), "user", "role");
    expect_eq(fable_input_of(request), Value(input), "input document");
}

TEST_CASE("FableStage: run gives the transport the time that is left, never more than the limit") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply());
    EvidenceRegistry evidence;

    static_cast<void>(FableStage(make_config(), post.function())
                          .run(Stage::Research, "SYSTEM", question_input(), evidence));

    const auto timeout = post.requests().at(0).timeout;
    expect(timeout > std::chrono::seconds(0), "positive");
    expect(timeout <= std::chrono::seconds(1800), "at most the stage limit");
}

TEST_CASE("FableStage: run returns the report and records the sources it found") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply("Research finish"));
    EvidenceRegistry evidence;

    const std::string report = FableStage(make_config(), post.function())
                                   .run(Stage::Research, "SYSTEM", question_input(), evidence);

    expect_eq(report, "Research finish\n", "report");
    expect(evidence.contains("https://example.org/facts"), "source recorded");
}

TEST_CASE("FableStage: run continues a paused turn with the blocks it received and the container") {
    const CerrCapture quiet;
    FakePost post;
    const Value paused = paused_reply(fable_reply("Research start", "s1"), "container-test");
    post.reply(paused).reply(fable_reply("Research finish", "s2"));
    EvidenceRegistry evidence;

    const std::string report = FableStage(make_config(), post.function())
                                   .run(Stage::Research, "SYSTEM", question_input(), evidence);

    expect_eq(post.call_count(), 2U, "requests");
    const Value first = body_of(post.requests().at(0));
    const Value second = body_of(post.requests().at(1));
    expect(!first.as_object().contains("container"), "no container in the first request");
    expect_eq(text_member(second, "container"), "container-test", "container");
    expect_eq(items(member(second, "messages")).size(), 2U, "messages");
    expect_eq(text_member(items(member(second, "messages")).at(1), "role"), "assistant", "role");
    expect_eq(
        member(items(member(second, "messages")).at(1), "content"),
        member(paused, "content"),
        "blocks go back unchanged");
    expect_eq(report, "Research start\nResearch finish\n", "report of the whole turn");
}

TEST_CASE("FableStage: run continues without a container when the pause named none") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(with_stop_reason(fable_reply("part one", "s1"), "pause_turn"))
        .reply(fable_reply("part two", "s2"));
    EvidenceRegistry evidence;

    static_cast<void>(FableStage(make_config(), post.function())
                          .run(Stage::Research, "SYSTEM", question_input(), evidence));

    expect(!body_of(post.requests().at(1)).as_object().contains("container"), "no container");
}

TEST_CASE("FableStage: run accepts a search made in an earlier response of the same turn") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(paused_reply(fable_reply("searched", "s1"), "c"))
        .reply(
            parse(R"({"stop_reason":"end_turn","content":[{"type":"text","text":"concluded"}]})"));
    EvidenceRegistry evidence;

    const std::string report = FableStage(make_config(), post.function())
                                   .run(Stage::Research, "SYSTEM", question_input(), evidence);

    expect_eq(report, "searched\nconcluded\n", "report");
}

TEST_CASE("FableStage: run fails when no web search succeeded, whatever the model claims") {
    struct Case {
        const char* label;
        const char* reply;
    };
    const Case cases[] = {
        {"no search at all",
         R"({"stop_reason":"end_turn","content":[{"type":"text","text":"I searched"}]})"},
        {"usage without a result block",
         R"({"stop_reason":"end_turn","content":[{"type":"text","text":"x"}],"usage":{"server_tool_use":{"web_search_requests":1}}})"},
        {"result block without usage",
         R"({"stop_reason":"end_turn","content":[{"type":"web_search_tool_result","tool_use_id":"s","content":[]},{"type":"text","text":"x"}]})"},
    };

    for (const Case& test : cases) {
        const CerrCapture quiet;
        FakePost post;
        post.reply(parse(test.reply));
        EvidenceRegistry evidence;

        const auto failure = failure_of([&] {
            static_cast<void>(FableStage(make_config(), post.function())
                                  .run(Stage::Research, "SYSTEM", question_input(), evidence));
        });

        expect_eq(failure.code, "WEB_SEARCH_REQUIRED", test.label);
        expect_eq(post.call_count(), 1U, std::string(test.label) + ": requests");
    }
}

TEST_CASE("FableStage: run fails on a report that is blank") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply("   \n"));
    EvidenceRegistry evidence;

    const auto failure = failure_of([&] {
        static_cast<void>(FableStage(make_config(), post.function())
                              .run(Stage::Research, "SYSTEM", question_input(), evidence));
    });

    expect_eq(failure.code, "EMPTY_RESPONSE", "code");
}

TEST_CASE(
    "FableStage: run fails when the model stops for a reason other than the end of its turn") {
    struct Case {
        const char* stop_reason;
        const char* code;
    };
    const Case cases[] = {
        {"max_tokens", "TOKEN_LIMIT"},
        {"refusal", "MODEL_REFUSAL"},
        {"tool_use", "INCOMPLETE_RESPONSE"},
        {"stop_sequence", "INCOMPLETE_RESPONSE"},
        {"", "INCOMPLETE_RESPONSE"},
    };

    for (const Case& test : cases) {
        const CerrCapture quiet;
        FakePost post;
        post.reply(with_stop_reason(fable_reply(), test.stop_reason));
        EvidenceRegistry evidence;

        const auto failure = failure_of([&] {
            static_cast<void>(FableStage(make_config(), post.function())
                                  .run(Stage::Research, "SYSTEM", question_input(), evidence));
        });

        expect_eq(failure.code, test.code, test.stop_reason);
    }
}

TEST_CASE("FableStage: run fails before any request when the time limit is already used up") {
    const CerrCapture quiet;
    FakePost post;
    Config config = make_config();
    config.stage_timeout = std::chrono::seconds(0);
    EvidenceRegistry evidence;

    const auto failure = failure_of([&] {
        static_cast<void>(FableStage(config, post.function())
                              .run(Stage::Research, "SYSTEM", question_input(), evidence));
    });

    expect_eq(failure.code, "TIMEOUT", "code");
    expect_eq(post.call_count(), 0U, "requests");
}

TEST_CASE("FableStage: run stops after 64 responses of a turn that keeps pausing") {
    const CerrCapture quiet;
    FakePost post;
    for (int response = 0; response < 64; ++response) {
        post.reply(paused_reply(fable_reply("again"), "container"));
    }
    EvidenceRegistry evidence;

    const auto failure = failure_of([&] {
        static_cast<void>(FableStage(make_config(), post.function())
                              .run(Stage::Research, "SYSTEM", question_input(), evidence));
    });

    expect_eq(failure.code, "CONTINUATION_LIMIT", "code");
    expect_eq(post.call_count(), 64U, "requests");
}

TEST_CASE("FableStage: run refuses a request that is just above 96 MiB") {
    const CerrCapture quiet;
    FakePost post;
    EvidenceRegistry evidence;
    const Object huge{{"question", std::string(std::size_t{96} * 1024 * 1024 + 1024, 'q')}};

    const auto failure = failure_of([&] {
        static_cast<void>(FableStage(make_config(), post.function())
                              .run(Stage::Research, "SYSTEM", huge, evidence));
    });

    expect_eq(failure.code, "REQUEST_TOO_LARGE", "code");
    expect_eq(post.call_count(), 0U, "requests");
}

TEST_CASE("FableStage: run lets a failure of the provider call through unchanged") {
    const CerrCapture quiet;
    FakePost post;
    post.fail("HTTP_429");
    EvidenceRegistry evidence;

    const auto error = upstream_error_of([&] {
        static_cast<void>(FableStage(make_config(), post.function())
                              .run(Stage::Research, "SYSTEM", question_input(), evidence));
    });

    expect_eq(error.code, "HTTP_429", "code");
    expect_eq(post.call_count(), 1U, "requests: nothing is retried");
}

TEST_CASE("FableStage: run reports a failure with the stage it was asked to run for") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(with_stop_reason(fable_reply(), "refusal"));
    EvidenceRegistry evidence;

    const auto failure = failure_of([&] {
        static_cast<void>(FableStage(make_config(), post.function())
                              .run(Stage::Critique, "SYSTEM", question_input(), evidence));
    });

    expect_eq(static_cast<int>(failure.stage), static_cast<int>(Stage::Critique), "stage");
}

TEST_CASE("FableStage: run appends a note about the pages that could not be fetched") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(with_block(
        fable_reply("report"),
        parse(
            R"({"type":"web_fetch_tool_result","content":{"type":"web_fetch_tool_result_error","error_code":"url_not_accessible"}})")));
    EvidenceRegistry evidence;

    const std::string report = FableStage(make_config(), post.function())
                                   .run(Stage::Research, "SYSTEM", question_input(), evidence);

    expect_eq(
        report,
        "report\n\nWeb Fetch limitations (some documents were unavailable): "
        "[\"url_not_accessible\"]",
        "report");
}

TEST_CASE("FableStage: run writes one summary line to stderr and never the question") {
    CerrCapture log;
    FakePost post;
    post.reply(fable_reply());
    EvidenceRegistry evidence;
    const Object input{{"question", "SECRET-QUESTION"}};

    static_cast<void>(
        FableStage(make_config(), post.function()).run(Stage::Critique, "SYSTEM", input, evidence));

    const std::string text = log.text();
    expect_contains(text, "Verify stage=fable_critique elapsed_s=", "stage and time");
    expect_contains(
        text,
        " web_search_usage=1 successful_search_results=1 input_tokens=0 output_tokens=0\n",
        "counters");
    expect(text.find("SECRET-QUESTION") == std::string::npos, "the question is not logged");
    expect(text.find("test-anthropic-key") == std::string::npos, "the key is not logged");
}

}  // namespace
