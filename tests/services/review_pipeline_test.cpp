#include "services/review_pipeline.hpp"

#include <chrono>
#include <stdexcept>
#include <string>
#include <vector>

#include "models/context_message.hpp"
#include "services/upstream_error.hpp"
#include "support/cerr_capture.hpp"
#include "support/fake_post.hpp"
#include "support/gate.hpp"
#include "support/json_builders.hpp"
#include "support/provider_replies.hpp"
#include "support/request_inspection.hpp"
#include "support/review_script.hpp"
#include "support/test.hpp"
#include "support/test_config.hpp"
#include "support/thrown.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_contains;
using mini_test::expect_eq;
using mini_test::require_eq;
using verify::json::member;
using verify::json::text_member;
using verify::json::Value;
using verify::models::ContextMessage;
using verify::models::ReviewInput;
using verify::models::Role;
using verify::models::Stage;
using verify::services::PostRequest;
using verify::services::ReviewPipeline;
using verify::services::UpstreamError;
using verify::test_support::astra_input_of;
using verify::test_support::astra_reply;
using verify::test_support::body_of;
using verify::test_support::CerrCapture;
using verify::test_support::fable_input_of;
using verify::test_support::failure_of;
using verify::test_support::FakePost;
using verify::test_support::Gate;
using verify::test_support::make_config;
using verify::test_support::parse;
using verify::test_support::script_successful_review;

ReviewInput default_input() {
    return ReviewInput(
        "Question",
        "Nine planets",
        {ContextMessage{Role::User, "Previous scope"},
         ContextMessage{Role::Assistant, "Earlier reply"}},
        false,
        "operation-1");
}

Value fable_critique() {
    return parse(
        R"({"stop_reason":"end_turn","content":[{"type":"text","text":"Fable critique"}]})");
}

std::string review(FakePost& post, ReviewPipeline::StageObserver observe = [](Stage) {}) {
    const ReviewPipeline pipeline(make_config(), post.function(), [] {
        return std::chrono::system_clock::time_point(std::chrono::seconds(1796293230));
    });
    return pipeline.review(default_input(), observe);
}

TEST_CASE("ReviewPipeline: critics run concurrently on the same input without tools") {
    const CerrCapture quiet;
    Gate fable_arrived;
    Gate astra_arrived;
    FakePost post;
    post.respond_with(Stage::Critique, [&fable_arrived, &astra_arrived](const PostRequest&) {
        fable_arrived.open();
        astra_arrived.wait();
        return fable_critique();
    });
    post.respond_with(Stage::Astra, [&fable_arrived, &astra_arrived](const PostRequest&) {
        astra_arrived.open();
        fable_arrived.wait();
        return astra_reply("Astra critique");
    });
    post.reply(Stage::Luna, astra_reply("Combined critique and summary."));

    expect_eq(review(post), "Combined critique and summary.", "final result");
    const auto calls = post.requests();
    require_eq(calls.size(), 3U, "two critiques followed by synthesis");
    const auto& fable = calls[calls[0].stage == Stage::Critique ? 0U : 1U];
    const auto& astra = calls[calls[0].stage == Stage::Astra ? 0U : 1U];
    const Value expected =
        parse(R"({"question":"Question","context":[{"role":"user","content":"Previous scope"},)"
              R"({"role":"assistant","content":"Earlier reply"}],"context_complete":false,)"
              R"("as_of":"2026-12-03T10:20:30Z","answer":"Nine planets"})");
    expect_eq(fable_input_of(fable), expected, "Fable input");
    expect_eq(astra_input_of(astra), expected, "Astra input");
    expect_eq(text_member(body_of(fable), "speed"), "fast", "Fable fast");
    expect_eq(text_member(body_of(astra), "service_tier"), "fast", "Astra fast");
    expect_eq(
        text_member(member(body_of(fable), "output_config"), "effort"), "low", "Fable effort");
    expect_eq(text_member(member(body_of(astra), "reasoning"), "effort"), "low", "Astra effort");
    expect(!body_of(fable).as_object().contains("tools"), "Fable no tools");
    expect(!body_of(astra).as_object().contains("tools"), "Astra no tools");

    const PostRequest& luna = calls[2];
    expect(luna.stage == Stage::Luna, "synthesis runs last");
    expect_eq(text_member(body_of(luna), "model"), "gpt-6-luna", "synthesis model");
    expect_eq(text_member(body_of(luna), "instructions"), "LUNA PROMPT", "synthesis prompt");
    expect(!body_of(luna).as_object().contains("tools"), "Luna no tools");
    const Value input = astra_input_of(luna);
    expect_eq(
        text_member(input, "fable_critique"), "Fable critique\n", "Fable's complete critique");
    expect_eq(text_member(input, "astra_critique"), "Astra critique", "Astra's complete critique");
    expect_eq(text_member(input, "answer"), "Nine planets", "original answer");
    for (const auto& call : calls) {
        expect(call.body.find("operation-1") == std::string::npos, "no request ID sent upstream");
    }
}

TEST_CASE("ReviewPipeline: reports the critique group, synthesis, and validation") {
    const CerrCapture quiet;
    FakePost post;
    script_successful_review(post);
    std::vector<Stage> stages;

    static_cast<void>(review(post, [&stages](Stage stage) { stages.push_back(stage); }));

    require_eq(stages.size(), 3U, "stages");
    expect(stages[0] == Stage::Critique, "critiques");
    expect(stages[1] == Stage::Luna, "synthesis");
    expect(stages[2] == Stage::Validation, "validation");
}

TEST_CASE("ReviewPipeline: reports the failing provider stage and waits for both critics") {
    for (Stage stage : {Stage::Critique, Stage::Astra, Stage::Luna}) {
        const CerrCapture quiet;
        FakePost post;
        post.fail(stage, "HTTP_429");
        script_successful_review(post);

        const auto failure = failure_of([&post] { static_cast<void>(review(post)); });

        expect(failure.stage == stage, "stage");
        expect_eq(failure.code, "HTTP_429", "code");
        expect_eq(
            post.call_count(), stage == Stage::Luna ? 3U : 2U, "no retries or early synthesis");
    }
}

TEST_CASE("ReviewPipeline: rejects unsupported URLs in the synthesis") {
    const CerrCapture quiet;
    FakePost post;
    script_successful_review(post, "[unknown](https://example.org/fake)");

    const auto failure = failure_of([&post] { static_cast<void>(review(post)); });

    expect(failure.stage == Stage::Validation, "stage");
    expect_eq(failure.code, "UNVERIFIED_URL", "code");
    expect_eq(post.call_count(), 3U, "no retry");
}

TEST_CASE("ReviewPipeline: unexpected provider errors do not expose internal details") {
    const CerrCapture log;
    FakePost post;
    post.respond_with(Stage::Astra, [](const PostRequest&) -> Value {
        throw std::runtime_error("secret internal detail");
    });
    script_successful_review(post);

    const auto failure = failure_of([&post] { static_cast<void>(review(post)); });

    expect(failure.stage == Stage::Astra, "stage");
    expect_eq(failure.code, "API_OR_PROTOCOL_ERROR", "code");
    expect(log.text().find("secret internal detail") == std::string::npos, "no secret in log");
}

TEST_CASE("ReviewPipeline: redacted provider failures retain their diagnostic details") {
    const CerrCapture log;
    FakePost post;
    post.respond_with(Stage::Critique, [](const PostRequest&) -> Value {
        throw UpstreamError("STREAM_ERROR", "Provider stream reported failure: overloaded_error");
    });
    script_successful_review(post);

    const auto failure = failure_of([&post] { static_cast<void>(review(post)); });

    expect(failure.stage == Stage::Critique, "stage");
    expect_eq(failure.code, "STREAM_ERROR", "code");
    expect_contains(
        log.text(),
        " detail=\"Provider stream reported failure: overloaded_error\"\n",
        "provider diagnostic");
}

}  // namespace
