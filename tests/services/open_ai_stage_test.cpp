#include "services/open_ai_stage.hpp"

#include <chrono>
#include <string>

#include "models/config.hpp"
#include "models/stage.hpp"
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
using verify::json::Object;
using verify::json::text_member;
using verify::json::Value;
using verify::models::Config;
using verify::models::Stage;
using verify::services::OpenAiStage;
using verify::services::PostRequest;
using verify::test_support::body_of;
using verify::test_support::CerrCapture;
using verify::test_support::failure_of;
using verify::test_support::FakePost;
using verify::test_support::header_value;
using verify::test_support::make_config;
using verify::test_support::parse;
using verify::test_support::responses_input_of;
using verify::test_support::responses_reply;
using verify::test_support::upstream_error_of;

Object arbitration_input() {
    return {{"question", "Question"}, {"answer", "Nine planets"}, {"critique", "Eight, not nine"}};
}

TEST_CASE("OpenAiStage: run posts to the OpenAI Responses endpoint with a bearer token") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(responses_reply("Eight planets."));

    static_cast<void>(OpenAiStage(make_config(), post.function()).run(arbitration_input()));

    const PostRequest request = post.requests().at(0);
    expect_eq(request.url, "https://api.openai.com/v1/responses", "url");
    expect_eq(
        static_cast<int>(request.provider),
        static_cast<int>(verify::models::Provider::OpenAI),
        "provider");
    expect_eq(header_value(request, "Authorization"), "Bearer test-openai-key", "authorization");
    expect_eq(header_value(request, "Content-Type"), "application/json", "content type");
}

TEST_CASE("OpenAiStage: run asks for a streamed answer at low effort that is not stored") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(responses_reply("Eight planets."));

    static_cast<void>(OpenAiStage(make_config(), post.function()).run(arbitration_input()));

    const Value body = body_of(post.requests().at(0));
    expect_eq(text_member(body, "model"), "gpt-6.2-astra", "model");
    expect_eq(text_member(body, "instructions"), "LUNA PROMPT", "instructions");
    expect_eq(verify::json::member(body, "store"), Value(false), "store");
    expect_eq(verify::json::member(body, "stream"), Value(true), "stream");
    expect_eq(verify::json::member(body, "max_output_tokens"), Value(128000), "max_output_tokens");
    expect_eq(verify::json::member(body, "reasoning"), parse(R"({"effort":"low"})"), "reasoning");
    expect_eq(verify::json::member(body, "text"), parse(R"({"verbosity":"low"})"), "text");
    expect_eq(text_member(body, "truncation"), "disabled", "truncation");
}

TEST_CASE("OpenAiStage: run gives Astra the input document and web search") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(responses_reply("Eight planets."));
    const Object input = arbitration_input();

    static_cast<void>(OpenAiStage(make_config(), post.function()).run(input));

    const PostRequest request = post.requests().at(0);
    expect_eq(responses_input_of(request), Value(input), "input document");
    expect_eq(verify::json::member(body_of(request), "tools"),
              parse(R"([{"type":"web_search"}])"), "native web search");
}

TEST_CASE("OpenAiStage: run lets the transport wait as long as the stage limit allows") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(responses_reply("Eight planets."));
    Config config = make_config();
    config.stage_timeout = std::chrono::seconds(300);

    static_cast<void>(OpenAiStage(config, post.function()).run(arbitration_input()));

    expect_eq(post.requests().at(0).timeout, std::chrono::seconds(300), "timeout");
}

TEST_CASE("OpenAiStage: run returns the answer text and skips the reasoning items") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(responses_reply("Eight planets."));

    const auto result = OpenAiStage(make_config(), post.function()).run(arbitration_input());

    expect_eq(result.answer, "Eight planets.", "answer");
}

TEST_CASE("OpenAiStage: run joins the text parts of the answer") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(parse(
        R"({"status":"completed","output":[{"type":"reasoning"},{"type":"web_search_call","status":"completed","action":{"type":"search"}},
            {"type":"message","content":[{"type":"output_text","text":"Eight "},{"type":"output_text","text":"planets."}]},
            {"type":"message","content":[{"type":"output_text","text":" Sure."}]}]})"));

    const auto result = OpenAiStage(make_config(), post.function()).run(arbitration_input());

    expect_eq(result.answer, "Eight planets. Sure.", "answer");
}

TEST_CASE("OpenAiStage: run refuses a response that did not complete") {
    const char* const statuses[] = {
        R"({"status":"incomplete","output":[]})",
        R"({"status":"failed","output":[]})",
        R"({"status":"in_progress","output":[]})",
        R"({"output":[]})",
        R"({"status":5,"output":[]})",
    };

    for (const char* response : statuses) {
        const CerrCapture quiet;
        FakePost post;
        post.reply(parse(response));

        const auto failure = failure_of([&] {
            static_cast<void>(OpenAiStage(make_config(), post.function()).run(arbitration_input()));
        });

        expect_eq(failure.code, "INCOMPLETE_RESPONSE", response);
        expect_eq(static_cast<int>(failure.stage), static_cast<int>(Stage::Luna), response);
    }
}

TEST_CASE("OpenAiStage: run refuses when Astra declines to answer") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(parse(
        R"({"status":"completed","output":[{"type":"message","content":[{"type":"refusal","refusal":"no"}]}]})"));

    const auto failure = failure_of([&] {
        static_cast<void>(OpenAiStage(make_config(), post.function()).run(arbitration_input()));
    });

    expect_eq(failure.code, "MODEL_REFUSAL", "code");
}

TEST_CASE("OpenAiStage: run refuses a completed response that holds no answer text") {
    struct Case {
        const char* label;
        const char* response;
    };
    const Case cases[] = {
        {"no output", R"({"status":"completed"})"},
        {"empty output", R"({"status":"completed","output":[]})"},
        {"only reasoning", R"({"status":"completed","output":[{"type":"reasoning"}]})"},
        {"blank text",
         R"({"status":"completed","output":[{"type":"message","content":[{"type":"output_text","text":"  \n"}]}]})"},
        {"message without content", R"({"status":"completed","output":[{"type":"message"}]})"},
    };

    for (const Case& test : cases) {
        const CerrCapture quiet;
        FakePost post;
        post.reply(parse(test.response));

        const auto failure = failure_of([&] {
            static_cast<void>(OpenAiStage(make_config(), post.function()).run(arbitration_input()));
        });

        expect_eq(failure.code, "EMPTY_RESPONSE", test.label);
    }
}

TEST_CASE("OpenAiStage: rejects a failed search even when a response includes answer text") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(parse(
        R"({"status":"completed","output":[{"type":"web_search_call","status":"failed",)"
        R"("action":{"type":"search"}},{"type":"message","content":[)"
        R"({"type":"output_text","text":"Eight planets."}]}]})"));

    const auto failure = failure_of([&] {
        static_cast<void>(OpenAiStage(make_config(), post.function()).run(arbitration_input()));
    });

    expect_eq(failure.code, "SEARCH_NOT_PERFORMED", "failed search is insufficient");
    expect(failure.stage == Stage::Luna, "synthesis stage");
}

TEST_CASE("OpenAiStage: run lets a failure of the provider call through unchanged") {
    const CerrCapture quiet;
    FakePost post;
    post.fail("TIMEOUT");

    const auto error = upstream_error_of([&] {
        static_cast<void>(OpenAiStage(make_config(), post.function()).run(arbitration_input()));
    });

    expect_eq(error.code, "TIMEOUT", "code");
    expect_eq(post.call_count(), 1U, "requests: nothing is retried");
}

TEST_CASE("OpenAiStage: run writes one summary line to stderr and never the input") {
    CerrCapture log;
    FakePost post;
    post.reply(responses_reply("Eight planets."));
    const Object input{{"question", "SECRET-QUESTION"}};

    static_cast<void>(OpenAiStage(make_config(), post.function()).run(input));

    const std::string text = log.text();
    expect_contains(text, "Verify stage=luna elapsed_s=", "stage and time");
    expect_contains(text, " input_tokens=11 output_tokens=7\n", "counters");
    expect(text.find("SECRET-QUESTION") == std::string::npos, "the input is not logged");
    expect(text.find("test-openai-key") == std::string::npos, "the key is not logged");
}

}  // namespace
