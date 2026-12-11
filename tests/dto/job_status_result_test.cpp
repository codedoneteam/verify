#include "dto/job_status_result.hpp"

#include <chrono>
#include <cstdint>
#include <string>

#include "models/job_status.hpp"
#include "models/stage.hpp"
#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_contains;
using mini_test::expect_eq;
using verify::dto::JobStatusResult;
using verify::json::items;
using verify::json::member;
using verify::json::text_member;
using verify::json::unsigned_number;
using verify::json::Value;
using verify::models::JobState;
using verify::models::JobStatus;
using verify::models::Stage;
using verify::test_support::parse;

/// The text block of a tool result: what the user would read.
std::string text_of(const Value& result) {
    return text_member(items(member(result, "content")).at(0), "text");
}

JobStatus status_of(JobState state, Stage stage) {
    JobStatus status;
    status.state = state;
    status.job_id = "job-1";
    status.stage = stage;
    return status;
}

TEST_CASE("JobStatusResult: a pending job shows its stage, its age and that no pause is needed") {
    JobStatus status = status_of(JobState::Pending, Stage::Critique);
    status.elapsed = std::chrono::seconds(48);

    const Value result = JobStatusResult::from_status(status).to_json();

    const Value data = member(result, "structuredContent");
    expect_eq(text_member(data, "status"), "pending", "status");
    expect_eq(text_member(data, "job_id"), "job-1", "job id");
    expect_eq(text_member(data, "stage"), "fable_critique", "stage");
    expect_eq(unsigned_number(member(data, "retry_after_seconds")), std::uint64_t{0}, "retry");
    expect_eq(unsigned_number(member(data, "elapsed_seconds")), std::uint64_t{48}, "elapsed");
    expect_eq(parse(text_of(result)), data, "the text carries the same data");
    expect_eq(member(result, "isError"), Value(false), "isError");
}

TEST_CASE("JobStatusResult: a pending job asks the client to keep polling and not to start again") {
    const Value result =
        JobStatusResult::from_status(status_of(JobState::Pending, Stage::DeepSeek)).to_json();

    const std::string message = text_member(member(result, "structuredContent"), "message");

    expect_contains(message, "get_review", "the call to make");
    expect_contains(message, "job_id", "the id to use");
    expect_contains(message, "Не запускайте review_answer повторно", "no second review");
    expect_contains(message, "пока status не станет completed или failed", "until it ends");
    expect_contains(message, "?", "what the user sends to fetch the result later");
}

TEST_CASE("JobStatusResult: only a pending job carries the polling message and its age") {
    JobStatus completed = status_of(JobState::Completed, Stage::Validation);
    completed.final_answer = "Eight planets.";
    JobStatus failed = status_of(JobState::Failed, Stage::DeepSeek);
    failed.error_code = "MODEL_REFUSAL";

    for (const JobStatus& status : {completed, failed}) {
        const Value data =
            member(JobStatusResult::from_status(status).to_json(), "structuredContent");

        expect(!data.as_object().contains("message"), "no message");
        expect(!data.as_object().contains("elapsed_seconds"), "no age");
        expect(!data.as_object().contains("retry_after_seconds"), "no retry");
    }
}

TEST_CASE("JobStatusResult: a completed job shows only its final answer as text") {
    JobStatus status = status_of(JobState::Completed, Stage::Validation);
    status.final_answer = "Eight planets.";

    const Value result = JobStatusResult::from_status(status).to_json();

    expect_eq(text_of(result), "Eight planets.", "text");
    expect_eq(
        member(result, "structuredContent"),
        parse(
            R"({"status":"completed","job_id":"job-1","stage":"validation","final_answer":"Eight planets."})"),
        "structured content");
    expect_eq(member(result, "isError"), Value(false), "isError");
}

TEST_CASE(
    "JobStatusResult: a failed job shows the stage and the reason and is marked as an error") {
    JobStatus status = status_of(JobState::Failed, Stage::DeepSeek);
    status.error_code = "MODEL_REFUSAL";
    status.error_message = "DeepSeek declined the request";

    const Value result = JobStatusResult::from_status(status).to_json();

    const char* const expected =
        R"({"status":"failed","job_id":"job-1","stage":"deepseek_critique",)"
        R"("error":{"stage":"deepseek_critique","code":"MODEL_REFUSAL","message":"DeepSeek declined the request"}})";
    expect_eq(text_of(result), expected, "text");
    expect_eq(member(result, "structuredContent"), parse(expected), "structured content");
    expect_eq(member(result, "isError"), Value(true), "isError");
}

TEST_CASE("JobStatusResult: from_status names the stage the way the protocol does") {
    expect_eq(
        JobStatusResult::from_status(status_of(JobState::Pending, Stage::Critique)).stage,
        "fable_critique",
        "stage");
}

}  // namespace
