#include "services/fable_stage.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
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
using verify::json::unsigned_number;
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
using verify::test_support::fable_reply_without_hits;
using verify::test_support::failure_of;
using verify::test_support::FakePost;
using verify::test_support::header_value;
using verify::test_support::make_config;
using verify::test_support::parse;
using verify::test_support::paused_reply;
using verify::test_support::upstream_error_of;
using verify::test_support::with_block;
using verify::test_support::with_stop_reason;
using verify::test_support::with_tokens;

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
                          .run(Stage::Critique, "SYSTEM", question_input(), evidence));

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

TEST_CASE("FableStage: run asks Fable for a streamed answer at standard speed and low effort") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply());
    EvidenceRegistry evidence;

    static_cast<void>(FableStage(make_config(), post.function())
                          .run(Stage::Critique, "SYSTEM", question_input(), evidence));

    const Value body = body_of(post.requests().at(0));
    expect_eq(text_member(body, "model"), "claude-fable-5-2", "model");
    expect(!body.as_object().contains("speed"), "Fable uses the default speed");
    expect_eq(member(body, "max_tokens"), Value(128000), "max_tokens");
    expect_eq(member(body, "stream"), Value(true), "stream");
    expect_eq(member(body, "output_config"), parse(R"({"effort":"low"})"), "output_config");
    expect_eq(text_member(body, "system"), "SYSTEM", "system prompt");
}

TEST_CASE("FableStage: run offers the native search and fetch tools without a usage cap") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply());
    EvidenceRegistry evidence;

    static_cast<void>(FableStage(make_config(), post.function())
                          .run(Stage::Critique, "SYSTEM", question_input(), evidence));

    expect_eq(
        member(body_of(post.requests().at(0)), "tools"),
        parse(
            R"([{"type":"web_search_20260318","name":"web_search","allowed_callers":["direct"],"response_inclusion":"full"},)"
            R"({"type":"web_fetch_20260318","name":"web_fetch","citations":{"enabled":true},"allowed_callers":["direct"],"response_inclusion":"full"}])"),
        "tools");
}

TEST_CASE("FableStage: run asks for the effort that is configured") {
    const char* const efforts[] = {"low", "medium", "high", "xhigh", "max"};

    for (const char* effort : efforts) {
        const CerrCapture quiet;
        FakePost post;
        post.reply(fable_reply());
        Config config = make_config();
        config.claude_effort = effort;
        EvidenceRegistry evidence;

        static_cast<void>(FableStage(config, post.function())
                              .run(Stage::Critique, "SYSTEM", question_input(), evidence));

        expect_eq(
            member(body_of(post.requests().at(0)), "output_config"),
            parse(std::string(R"({"effort":")") + effort + R"("})"),
            effort);
    }
}

TEST_CASE("FableStage: run caps the tools at the number of uses that is configured") {
    struct Case {
        const char* label;
        std::optional<std::uint64_t> search;
        std::optional<std::uint64_t> fetch;
    };
    const Case cases[] = {
        {"both", 10, 5},
        {"only the search", 3, std::nullopt},
        {"only the fetch", std::nullopt, 7},
    };

    for (const Case& test : cases) {
        const CerrCapture quiet;
        FakePost post;
        post.reply(fable_reply());
        Config config = make_config();
        config.search_max_uses = test.search;
        config.fetch_max_uses = test.fetch;
        EvidenceRegistry evidence;

        static_cast<void>(FableStage(config, post.function())
                              .run(Stage::Critique, "SYSTEM", question_input(), evidence));

        const Value tools = member(body_of(post.requests().at(0)), "tools");
        const Value& search = items(tools).at(0);
        const Value& fetch = items(tools).at(1);
        expect_eq(
            search.as_object().contains("max_uses"),
            test.search.has_value(),
            std::string(test.label) + ": search capped");
        expect_eq(
            fetch.as_object().contains("max_uses"),
            test.fetch.has_value(),
            std::string(test.label) + ": fetch capped");
        expect_eq(
            unsigned_number(member(search, "max_uses")),
            test.search.value_or(0),
            std::string(test.label) + ": search uses");
        expect_eq(
            unsigned_number(member(fetch, "max_uses")),
            test.fetch.value_or(0),
            std::string(test.label) + ": fetch uses");
    }
}

TEST_CASE("FableStage: run keeps every other part of the tools when it caps them") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply());
    Config config = make_config();
    config.search_max_uses = 10;
    config.fetch_max_uses = 5;
    EvidenceRegistry evidence;

    static_cast<void>(FableStage(config, post.function())
                          .run(Stage::Critique, "SYSTEM", question_input(), evidence));

    expect_eq(
        member(body_of(post.requests().at(0)), "tools"),
        parse(
            R"([{"type":"web_search_20260318","name":"web_search","allowed_callers":["direct"],"response_inclusion":"full","max_uses":10},)"
            R"({"type":"web_fetch_20260318","name":"web_fetch","citations":{"enabled":true},"allowed_callers":["direct"],"response_inclusion":"full","max_uses":5}])"),
        "tools");
}

TEST_CASE("FableStage: run asks for full tool results only from the tool versions that know how") {
    struct Case {
        const char* search_tool;
        const char* fetch_tool;
        bool search_full;
        bool fetch_full;
        bool search_direct;
        bool fetch_direct;
    };
    const Case cases[] = {
        {"web_search_20250305", "web_fetch_20250910", false, false, false, false},
        {"web_search_20260208", "web_fetch_20260208", false, false, false, false},
        {"web_search_20260209", "web_fetch_20260209", false, false, true, true},
        {"web_search_20260317", "web_fetch_20260317", false, false, true, true},
        {"web_search_20260318", "web_fetch_20260318", true, true, true, true},
        {"web_search_20270101", "web_fetch_20250910", true, false, true, false},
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
                              .run(Stage::Critique, "SYSTEM", question_input(), evidence));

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
        expect_eq(
            items(tools).at(0).as_object().contains("allowed_callers"),
            test.search_direct,
            label + " direct search");
        expect_eq(
            items(tools).at(1).as_object().contains("allowed_callers"),
            test.fetch_direct,
            label + " direct fetch");
    }
}

TEST_CASE("FableStage: run hands the input document over as the only user message") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply());
    EvidenceRegistry evidence;
    const Object input = question_input();

    static_cast<void>(
        FableStage(make_config(), post.function()).run(Stage::Critique, "SYSTEM", input, evidence));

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
                          .run(Stage::Critique, "SYSTEM", question_input(), evidence));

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
                                   .run(Stage::Critique, "SYSTEM", question_input(), evidence);

    expect_eq(report, "Research finish\nNative source: https://example.org/facts\n", "report");
    expect(evidence.contains("https://example.org/facts"), "source recorded");
}

TEST_CASE("FableStage: run continues a paused turn with the blocks it received and the container") {
    const CerrCapture quiet;
    FakePost post;
    const Value paused = paused_reply(fable_reply("Research start", "s1"), "container-test");
    post.reply(paused).reply(fable_reply("Research finish", "s2"));
    EvidenceRegistry evidence;

    const std::string report = FableStage(make_config(), post.function())
                                   .run(Stage::Critique, "SYSTEM", question_input(), evidence);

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
    expect_eq(
        report,
        "Research start\nNative source: https://example.org/facts\n"
        "Research finish\nNative source: https://example.org/facts\n",
        "report of the whole turn");
}

TEST_CASE("FableStage: run continues without a container when the pause named none") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(with_stop_reason(fable_reply("part one", "s1"), "pause_turn"))
        .reply(fable_reply("part two", "s2"));
    EvidenceRegistry evidence;

    static_cast<void>(FableStage(make_config(), post.function())
                          .run(Stage::Critique, "SYSTEM", question_input(), evidence));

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
                                   .run(Stage::Critique, "SYSTEM", question_input(), evidence);

    expect_eq(report, "searched\nNative source: https://example.org/facts\nconcluded\n", "report");
}

TEST_CASE("FableStage: requires a completed native search when search is enabled") {
    const char* const replies[] = {
        R"({"stop_reason":"end_turn","content":[{"type":"text","text":"x"}]})",
        R"({"stop_reason":"end_turn","content":[{"type":"text","text":"x"}],"usage":{"server_tool_use":{"web_search_requests":1}}})",
    };
    for (const char* reply : replies) {
        const CerrCapture quiet;
        FakePost post;
        post.reply(parse(reply));
        EvidenceRegistry evidence;
        const Config config = make_config();
        const FableStage stage(config, post.function());

        const auto failure = failure_of([&] {
            static_cast<void>(stage.run(Stage::Critique, "SYSTEM", question_input(), evidence));
        });

        expect_eq(failure.code, "SEARCH_NOT_PERFORMED", "must see a search result block");
    }
}

TEST_CASE("FableStage: accepts a completed search that finds no hits") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply_without_hits("x"));
    EvidenceRegistry evidence;

    const std::string critique = FableStage(make_config(), post.function())
                                     .run(Stage::Critique, "SYSTEM", question_input(), evidence);

    expect_eq(critique, "x\n", "critique");
    expect(evidence.to_json().empty(), "search returned no hits");
}

TEST_CASE("FableStage: run fails on a report that is blank") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply("   \n"));
    EvidenceRegistry evidence;

    const auto failure = failure_of([&] {
        static_cast<void>(FableStage(make_config(), post.function())
                              .run(Stage::Critique, "SYSTEM", question_input(), evidence));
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
                                  .run(Stage::Critique, "SYSTEM", question_input(), evidence));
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
                              .run(Stage::Critique, "SYSTEM", question_input(), evidence));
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
                              .run(Stage::Critique, "SYSTEM", question_input(), evidence));
    });

    expect_eq(failure.code, "CONTINUATION_LIMIT", "code");
    expect_eq(post.call_count(), 64U, "requests");
}

Config with_budget(std::uint64_t tokens) {
    Config config = make_config();
    config.stage_token_budget = tokens;
    return config;
}

/// The `max_tokens` that request number `index` asked for.
Value max_tokens_of(const FakePost& post, std::size_t index) {
    return member(body_of(post.requests().at(index)), "max_tokens");
}

TEST_CASE("FableStage: run asks for no more output than the token budget allows") {
    struct Case {
        const char* label;
        std::uint64_t budget;
        std::int64_t max_tokens;
    };
    const Case cases[] = {
        {"a small budget", 50'000, 50'000},
        {"a budget of exactly the largest output", 128'000, 128'000},
        {"a budget above the largest output", 500'000, 128'000},
        {"the smallest budget", 1000, 1000},
    };

    for (const Case& test : cases) {
        const CerrCapture quiet;
        FakePost post;
        post.reply(fable_reply());
        EvidenceRegistry evidence;

        static_cast<void>(FableStage(with_budget(test.budget), post.function())
                              .run(Stage::Critique, "SYSTEM", question_input(), evidence));

        expect_eq(max_tokens_of(post, 0), Value(test.max_tokens), test.label);
    }
}

TEST_CASE("FableStage: run asks a continuation for what is left of the token budget") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(paused_reply(with_tokens(fable_reply("one", "s1"), 30'000, 20'000), "c"))
        .reply(with_tokens(fable_reply("two", "s2"), 40'000, 10'000));
    EvidenceRegistry evidence;

    const std::string report = FableStage(with_budget(100'000), post.function())
                                   .run(Stage::Critique, "SYSTEM", question_input(), evidence);

    expect_eq(max_tokens_of(post, 0), Value(100'000), "the first request has the whole budget");
    expect_eq(max_tokens_of(post, 1), Value(50'000), "the second has what is left");
    expect_eq(
        report,
        "one\nNative source: https://example.org/facts\n"
        "two\nNative source: https://example.org/facts\n",
        "the turn went on");
}

TEST_CASE("FableStage: run counts the tokens of every response against the budget") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(paused_reply(with_tokens(fable_reply("one", "s1"), 10'000, 5'000), "c"))
        .reply(paused_reply(with_tokens(fable_reply("two", "s2"), 20'000, 5'000), "c"))
        .reply(with_tokens(fable_reply("three", "s3"), 1, 1));
    EvidenceRegistry evidence;

    static_cast<void>(FableStage(with_budget(100'000), post.function())
                          .run(Stage::Critique, "SYSTEM", question_input(), evidence));

    expect_eq(max_tokens_of(post, 1), Value(85'000), "after 15000 tokens");
    expect_eq(max_tokens_of(post, 2), Value(60'000), "after 40000 tokens");
}

TEST_CASE("FableStage: run stops a turn that goes on once the token budget is spent") {
    struct Case {
        const char* label;
        std::uint64_t input_tokens;
        std::uint64_t output_tokens;
    };
    const Case cases[] = {
        {"spent to the last token", 6000, 4000},
        {"spent and more", 8000, 5000},
        {"spent by the input alone", 12'000, 0},
    };

    for (const Case& test : cases) {
        const CerrCapture quiet;
        FakePost post;
        post.reply(paused_reply(
            with_tokens(fable_reply("part"), test.input_tokens, test.output_tokens), "c"));
        EvidenceRegistry evidence;

        const auto failure = failure_of([&] {
            static_cast<void>(FableStage(with_budget(10'000), post.function())
                                  .run(Stage::Critique, "SYSTEM", question_input(), evidence));
        });

        expect_eq(failure.code, "TOKEN_BUDGET_EXCEEDED", test.label);
        expect_eq(static_cast<int>(failure.stage), static_cast<int>(Stage::Critique), "the stage");
        expect_eq(post.call_count(), 1U, std::string(test.label) + ": no request is paid for");
    }
}

TEST_CASE("FableStage: run goes on while one token of the budget is left") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(paused_reply(with_tokens(fable_reply("one", "s1"), 6000, 3999), "c"))
        .reply(fable_reply("two", "s2"));
    EvidenceRegistry evidence;

    static_cast<void>(FableStage(with_budget(10'000), post.function())
                          .run(Stage::Critique, "SYSTEM", question_input(), evidence));

    expect_eq(post.call_count(), 2U, "requests");
    expect_eq(max_tokens_of(post, 1), Value(1), "one token left to ask for");
}

TEST_CASE("FableStage: run names the budget when a response was cut at the limit it set") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(with_stop_reason(fable_reply(), "max_tokens"));
    EvidenceRegistry evidence;

    const auto failure = failure_of([&] {
        static_cast<void>(FableStage(with_budget(20'000), post.function())
                              .run(Stage::Critique, "SYSTEM", question_input(), evidence));
    });

    expect_eq(failure.code, "TOKEN_BUDGET_EXCEEDED", "code");
}

TEST_CASE("FableStage: run keeps TOKEN_LIMIT for a cut-off that the budget did not cause") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(with_stop_reason(fable_reply(), "max_tokens"));
    EvidenceRegistry evidence;

    const auto failure = failure_of([&] {
        static_cast<void>(FableStage(with_budget(500'000), post.function())
                              .run(Stage::Critique, "SYSTEM", question_input(), evidence));
    });

    expect_eq(failure.code, "TOKEN_LIMIT", "the limit of 128000 was the model's, not the budget's");
}

TEST_CASE("FableStage: run lets a response finish that used more than the budget") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(with_tokens(fable_reply("done"), 15'000, 2000));
    EvidenceRegistry evidence;

    const std::string report = FableStage(with_budget(10'000), post.function())
                                   .run(Stage::Critique, "SYSTEM", question_input(), evidence);

    expect_eq(
        report,
        "done\nNative source: https://example.org/facts\n",
        "a finished turn is not thrown away");
}

TEST_CASE("FableStage: run has no budget unless one is configured") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(paused_reply(with_tokens(fable_reply("one", "s1"), 5'000'000, 5'000'000), "c"))
        .reply(paused_reply(with_tokens(fable_reply("two", "s2"), 5'000'000, 5'000'000), "c"))
        .reply(fable_reply("three", "s3"));
    EvidenceRegistry evidence;

    const std::string report = FableStage(make_config(), post.function())
                                   .run(Stage::Critique, "SYSTEM", question_input(), evidence);

    expect_eq(
        report,
        "one\nNative source: https://example.org/facts\n"
        "two\nNative source: https://example.org/facts\n"
        "three\nNative source: https://example.org/facts\n",
        "report");
    expect_eq(max_tokens_of(post, 1), Value(128'000), "second request");
    expect_eq(max_tokens_of(post, 2), Value(128'000), "third request");
}

TEST_CASE("FableStage: run refuses a request that is just above 96 MiB") {
    const CerrCapture quiet;
    FakePost post;
    EvidenceRegistry evidence;
    const Object huge{{"question", std::string(std::size_t{96} * 1024 * 1024 + 1024, 'q')}};

    const auto failure = failure_of([&] {
        static_cast<void>(FableStage(make_config(), post.function())
                              .run(Stage::Critique, "SYSTEM", huge, evidence));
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
                              .run(Stage::Critique, "SYSTEM", question_input(), evidence));
    });

    expect_eq(error.code, "HTTP_429", "code");
    expect_eq(post.call_count(), 1U, "requests: nothing is retried");
}

TEST_CASE("FableStage: run reports a failure with the stage it was asked to run for") {
    for (const Stage stage : {Stage::Critique, Stage::DeepSeek, Stage::Validation}) {
        const CerrCapture quiet;
        FakePost post;
        post.reply(with_stop_reason(fable_reply(), "refusal"));
        EvidenceRegistry evidence;

        const auto failure = failure_of([&] {
            static_cast<void>(FableStage(make_config(), post.function())
                                  .run(stage, "SYSTEM", question_input(), evidence));
        });

        expect_eq(static_cast<int>(failure.stage), static_cast<int>(stage), "stage");
    }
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
                                   .run(Stage::Critique, "SYSTEM", question_input(), evidence);

    expect_eq(
        report,
        "report\nNative source: https://example.org/facts\n"
        "\nWeb Fetch limitations (some documents were unavailable): "
        "[\"url_not_accessible\"]",
        "report");
}

constexpr const char* kCapRefusal =
    R"({"type":"web_search_tool_result","tool_use_id":"s9","content":{"type":"web_search_tool_result_error","error_code":"max_uses_exceeded"}})";

TEST_CASE("FableStage: run goes on after the cap refused searches and says so in the report") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(
        with_block(with_block(fable_reply("report"), parse(kCapRefusal)), parse(kCapRefusal)));
    EvidenceRegistry evidence;

    const std::string report = FableStage(make_config(), post.function())
                                   .run(Stage::Critique, "SYSTEM", question_input(), evidence);

    expect_eq(
        report,
        "report\nNative source: https://example.org/facts\n"
        "\nWeb Search limitation (the limit of searches was reached; refused searches: "
        "2): the verification may be incomplete.",
        "one search worked and two were refused");
}

TEST_CASE("FableStage: rejects a critique when the cap refused every search") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(parse(
        std::string(R"({"stop_reason":"end_turn","content":[)") + kCapRefusal +
        R"(,{"type":"text","text":"x"}],"usage":{"server_tool_use":{"web_search_requests":0}}})"));
    EvidenceRegistry evidence;

    const Config config = make_config();
    const FableStage stage(config, post.function());

    const auto failure = failure_of([&] {
        static_cast<void>(stage.run(Stage::Critique, "SYSTEM", question_input(), evidence));
    });

    expect_eq(failure.code, "SEARCH_NOT_PERFORMED", "search cap prevented all searches");
    expect(evidence.to_json().empty(), "no source for a refused search");
}

TEST_CASE("FableStage: run fails on any other error of a search and names its code") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(with_block(
        fable_reply(),
        parse(
            R"({"type":"web_search_tool_result","tool_use_id":"s9","content":{"type":"web_search_tool_result_error","error_code":"too_many_requests"}})")));
    EvidenceRegistry evidence;

    const auto failure = failure_of([&] {
        static_cast<void>(FableStage(make_config(), post.function())
                              .run(Stage::Critique, "SYSTEM", question_input(), evidence));
    });

    expect_eq(failure.code, "WEB_SEARCH_FAILED", "code");
    expect_eq(
        std::string(failure.what()),
        "Native Web Search returned an error: too_many_requests",
        "message");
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
