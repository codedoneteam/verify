#include "endpoints/get_review_endpoint.hpp"

#include <chrono>
#include <string>

#include "support/await_job.hpp"
#include "support/endpoint_stand.hpp"
#include "support/gate.hpp"
#include "support/gated_post.hpp"
#include "support/json_builders.hpp"
#include "support/messages.hpp"
#include "support/provider_replies.hpp"
#include "support/review_script.hpp"
#include "support/test.hpp"
#include "support/tool_results.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using verify::json::Object;
using verify::json::text_member;
using verify::json::Value;
using verify::test_support::await_job;
using verify::test_support::EndpointStand;
using verify::test_support::Gate;
using verify::test_support::hold_next_call;
using verify::test_support::is_error;
using verify::test_support::parse;
using verify::test_support::result_text;
using verify::test_support::kScriptedReview;
using verify::test_support::script_successful_review;
using verify::test_support::structured_content;
using verify::test_support::valid_review_arguments;

Value job_request(const std::string& job_id) {
    return Object{{"job_id", job_id}};
}

TEST_CASE("GetReviewEndpoint: handle turns bad arguments into a tool error") {
    const char* const arguments[] = {"[]", "{}", R"({"job_id":5})", R"({"job_id":"a","extra":1})"};
    EndpointStand stand;

    for (const char* text : arguments) {
        const Value result = stand.get_review().handle(parse(text));

        expect(is_error(result), std::string(text) + ": flagged as an error");
        expect_eq(result_text(result), "job_id must be a string", text);
    }
}

TEST_CASE("GetReviewEndpoint: handle tells that an unknown job must not be restarted") {
    EndpointStand stand;

    const Value result = stand.get_review().handle(job_request("no-such-job"));

    expect(is_error(result), "flagged as an error");
    expect_eq(
        result_text(result),
        "Unknown or expired job ID; do not start a new paid review automatically",
        "text");
}

TEST_CASE("GetReviewEndpoint: handle reports a finished review again, without a model") {
    EndpointStand stand;
    script_successful_review(stand.post());
    const Value started = stand.review_answer().handle(valid_review_arguments());

    const Value result =
        stand.get_review().handle(job_request(text_member(structured_content(started), "job_id")));

    expect(!is_error(result), "not an error");
    expect_eq(result_text(result), kScriptedReview, "text");
    expect_eq(stand.post().call_count(), 6U, "no new upstream calls");
}

TEST_CASE("GetReviewEndpoint: handle reports a running review as pending") {
    Gate arrived;
    Gate gate;
    EndpointStand stand(std::chrono::milliseconds(0));
    hold_next_call(stand.post(), arrived, gate);
    const std::string job_id = text_member(
        structured_content(stand.review_answer().handle(valid_review_arguments())), "job_id");

    const Value result = stand.get_review().handle(job_request(job_id));

    expect_eq(text_member(structured_content(result), "status"), "pending", "status");
    expect_eq(text_member(structured_content(result), "job_id"), job_id, "job id");
    gate.open();
    static_cast<void>(await_job(stand.jobs(), job_id));
}

TEST_CASE("GetReviewEndpoint: handle reports a failed review with its reason") {
    EndpointStand stand;
    stand.post()
        .fail(verify::models::Stage::Gemini, "HTTP_401")
        .fail(verify::models::Stage::Gemini, "HTTP_429")
        .fail(verify::models::Stage::DeepSeek, "HTTP_401")
        .fail(verify::models::Stage::DeepSeek, "HTTP_429")
        .fail(verify::models::Stage::Critique, "HTTP_401")
        .fail(verify::models::Stage::Critique, "HTTP_429");
    const Value started = stand.review_answer().handle(valid_review_arguments());

    const Value result =
        stand.get_review().handle(job_request(text_member(structured_content(started), "job_id")));

    expect(is_error(result), "flagged as an error");
    expect_eq(text_member(structured_content(result), "status"), "failed", "status");
    expect_eq(
        text_member(verify::json::member(structured_content(result), "error"), "code"),
        "ALL_CRITIQUES_FAILED",
        "error code");
}

}  // namespace
