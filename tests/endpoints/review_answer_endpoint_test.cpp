#include "endpoints/review_answer_endpoint.hpp"

#include <chrono>
#include <stdexcept>
#include <string>

#include "services/job_store.hpp"
#include "services/review_pipeline.hpp"
#include "support/await_job.hpp"
#include "support/endpoint_stand.hpp"
#include "support/fake_post.hpp"
#include "support/gate.hpp"
#include "support/gated_post.hpp"
#include "support/json_builders.hpp"
#include "support/messages.hpp"
#include "support/provider_replies.hpp"
#include "support/review_script.hpp"
#include "support/test.hpp"
#include "support/test_config.hpp"
#include "support/tool_results.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_contains;
using mini_test::expect_eq;
using verify::endpoints::ReviewAnswerEndpoint;
using verify::json::member;
using verify::json::text_member;
using verify::json::Value;
using verify::test_support::await_job;
using verify::test_support::EndpointStand;
using verify::test_support::FakePost;
using verify::test_support::Gate;
using verify::test_support::hold_next_call;
using verify::test_support::is_error;
using verify::test_support::make_config;
using verify::test_support::parse;
using verify::test_support::result_text;
using verify::test_support::kScriptedReview;
using verify::test_support::script_successful_review;
using verify::test_support::structured_content;
using verify::test_support::valid_review_arguments;
using verify::test_support::with;

constexpr std::chrono::milliseconds kNoWait{0};

TEST_CASE("ReviewAnswerEndpoint: handle reports a completed review with the answer as text") {
    EndpointStand stand;
    script_successful_review(stand.post(), "Eight planets.");

    const Value result = stand.review_answer().handle(valid_review_arguments());

    expect(!is_error(result), "not an error");
    expect_eq(result_text(result), kScriptedReview, "text");
    expect_eq(text_member(structured_content(result), "status"), "completed", "status");
    expect_eq(text_member(structured_content(result), "stage"), "validation", "stage");
    expect_eq(stand.post().call_count(), 6U, "upstream calls");
}

TEST_CASE("ReviewAnswerEndpoint: reports a completed review after one critic fails twice") {
    EndpointStand stand;
    stand.post().fail(verify::models::Stage::Critique, "TIMEOUT")
        .fail(verify::models::Stage::Critique, "TIMEOUT");
    script_successful_review(stand.post());

    const Value result = stand.review_answer().handle(valid_review_arguments());

    expect(!is_error(result), "review completed");
    expect_eq(text_member(structured_content(result), "status"), "completed", "status");
    const std::string answer = result_text(result);
    expect_contains(answer, "## Критика DeepSeek", "DeepSeek critique");
    expect_contains(answer, "## Критика Gemini", "Gemini critique");
    expect_contains(answer, "## Итоговый ответ Astra", "synthesis");
    expect(answer.find("## Критика Claude") == std::string::npos, "missing Claude omitted");
    expect_eq(stand.post().call_count(), 7U, "one retry");
}

TEST_CASE(
    "ReviewAnswerEndpoint: handle turns invalid arguments into tool errors, without a model") {
    struct Case {
        const char* label;
        Value arguments;
        const char* message;
    };
    const Case cases[] = {
        {"not an object", parse("[]"), "question and answer must be strings"},
        {"unknown member", with(valid_review_arguments(), "extra", 1), "Unknown review argument"},
        {"blank question",
         with(valid_review_arguments(), "question", " "),
         "question and answer must contain"},
        {"unknown role",
         with(valid_review_arguments(), "context", parse(R"([{"role":"tool","content":"x"}])")),
         "Invalid context role or content"},
    };
    EndpointStand stand;

    for (const Case& test : cases) {
        const Value result = stand.review_answer().handle(test.arguments);

        expect(is_error(result), std::string(test.label) + ": flagged as an error");
        expect_contains(result_text(result), test.message, test.label);
    }
    expect_eq(stand.post().call_count(), 0U, "upstream calls");
}

TEST_CASE("ReviewAnswerEndpoint: handle reports a failed review with its stage and code") {
    EndpointStand stand;
    stand.post()
        .fail(verify::models::Stage::Gemini, "HTTP_401")
        .fail(verify::models::Stage::Gemini, "HTTP_429")
        .fail(verify::models::Stage::DeepSeek, "HTTP_401")
        .fail(verify::models::Stage::DeepSeek, "HTTP_429")
        .fail(verify::models::Stage::Critique, "HTTP_401")
        .fail(verify::models::Stage::Critique, "HTTP_429");

    const Value result = stand.review_answer().handle(valid_review_arguments());

    expect(is_error(result), "flagged as an error");
    expect_eq(text_member(structured_content(result), "status"), "failed", "status");
    expect_eq(
        member(structured_content(result), "error"),
        parse(
            R"({"stage":"fable_critique","code":"ALL_CRITIQUES_FAILED","message":"All critiques failed"})"),
        "error");
}

TEST_CASE("ReviewAnswerEndpoint: handle answers pending while the review is still running") {
    Gate arrived;
    Gate gate;
    EndpointStand stand(kNoWait);
    hold_next_call(stand.post(), arrived, gate);

    const Value result = stand.review_answer().handle(valid_review_arguments());

    expect(!is_error(result), "not an error");
    expect_eq(
        member(structured_content(result), "retry_after_seconds"), Value(0), "poll immediately");
    expect_eq(text_member(structured_content(result), "status"), "pending", "status");
    expect_eq(text_member(structured_content(result), "stage"), "fable_critique", "stage");
    gate.open();
    static_cast<void>(await_job(stand.jobs(), text_member(structured_content(result), "job_id")));
}

TEST_CASE("ReviewAnswerEndpoint: handle refuses another review while one is running") {
    Gate arrived;
    Gate gate;
    EndpointStand stand(kNoWait);
    hold_next_call(stand.post(), arrived, gate);
    const Value running = stand.review_answer().handle(valid_review_arguments());
    arrived.wait();

    const Value result = stand.review_answer().handle(
        with(valid_review_arguments(), "question", "A different question"));

    expect(is_error(result), "flagged as an error");
    expect_eq(
        result_text(result),
        "A review is already running. Do not start another paid review.",
        "text");
    expect_eq(stand.post().call_count(), 3U, "only the critics were called");
    gate.open();
    static_cast<void>(await_job(stand.jobs(), text_member(structured_content(running), "job_id")));
}

TEST_CASE("ReviewAnswerEndpoint: handle joins the running review when the same request arrives") {
    Gate arrived;
    Gate gate;
    EndpointStand stand(kNoWait);
    hold_next_call(stand.post(), arrived, gate);
    const Value first = stand.review_answer().handle(valid_review_arguments());
    arrived.wait();

    const Value second = stand.review_answer().handle(valid_review_arguments());

    expect_eq(
        text_member(structured_content(second), "job_id"),
        text_member(structured_content(first), "job_id"),
        "same job");
    expect_eq(stand.post().call_count(), 3U, "only the critics were called");
    gate.open();
    static_cast<void>(await_job(stand.jobs(), text_member(structured_content(first), "job_id")));
}

TEST_CASE("ReviewAnswerEndpoint: handle returns the stored result for a repeated request id") {
    EndpointStand stand;
    script_successful_review(stand.post());
    const Value arguments = with(valid_review_arguments(), "request_id", "operation-1");
    const Value first = stand.review_answer().handle(arguments);

    const Value second = stand.review_answer().handle(arguments);

    expect_eq(result_text(second), kScriptedReview, "text");
    expect_eq(
        text_member(structured_content(second), "job_id"),
        text_member(structured_content(first), "job_id"),
        "same job");
    expect_eq(stand.post().call_count(), 6U, "no new upstream calls");
}

TEST_CASE("ReviewAnswerEndpoint: handle rejects a request id that belongs to other content") {
    EndpointStand stand;
    script_successful_review(stand.post());
    static_cast<void>(
        stand.review_answer().handle(with(valid_review_arguments(), "request_id", "operation-1")));

    const Value result = stand.review_answer().handle(
        with(with(valid_review_arguments(), "request_id", "operation-1"), "answer", "Different"));

    expect(is_error(result), "flagged as an error");
    expect_eq(result_text(result), "request_id already used for different input", "text");
    expect_eq(stand.post().call_count(), 6U, "no new upstream calls");
}

TEST_CASE("ReviewAnswerEndpoint: handle shows the text of a runtime error to the client") {
    FakePost post;
    verify::services::ReviewPipeline pipeline(make_config(), post.function());
    verify::services::JobStore jobs(
        pipeline, kNoWait, []() -> std::chrono::steady_clock::time_point {
            throw std::runtime_error("clock unavailable");
        });
    const ReviewAnswerEndpoint endpoint(jobs);

    const Value result = endpoint.handle(valid_review_arguments());

    expect(is_error(result), "flagged as an error");
    expect_eq(result_text(result), "clock unavailable", "text");
}

TEST_CASE("ReviewAnswerEndpoint: handle hides any other failure behind a generic error") {
    FakePost post;
    verify::services::ReviewPipeline pipeline(make_config(), post.function());
    verify::services::JobStore jobs(
        pipeline, kNoWait, []() -> std::chrono::steady_clock::time_point {
            throw std::logic_error("internal detail");
        });
    const ReviewAnswerEndpoint endpoint(jobs);

    const Value result = endpoint.handle(valid_review_arguments());

    expect(is_error(result), "flagged as an error");
    expect_eq(result_text(result), "Review failed", "text");
}

}  // namespace
