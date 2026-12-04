#include "dto/job_status_result.hpp"

#include <string>

#include "models/job_status.hpp"
#include "models/stage.hpp"
#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::dto::JobStatusResult;
using verify::json::items;
using verify::json::member;
using verify::json::text_member;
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

TEST_CASE("JobStatusResult: a pending job shows its stage and when to ask again") {
    const Value result =
        JobStatusResult::from_status(status_of(JobState::Pending, Stage::Critique)).to_json();

    expect_eq(
        text_of(result),
        R"({"status":"pending","job_id":"job-1","stage":"fable_critique","retry_after_seconds":10})",
        "text");
    expect_eq(
        member(result, "structuredContent"),
        parse(
            R"({"status":"pending","job_id":"job-1","stage":"fable_critique","retry_after_seconds":10})"),
        "structured content");
    expect_eq(member(result, "isError"), Value(false), "isError");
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
    JobStatus status = status_of(JobState::Failed, Stage::Astra);
    status.error_code = "MODEL_REFUSAL";
    status.error_message = "Astra declined the request";

    const Value result = JobStatusResult::from_status(status).to_json();

    const char* const expected =
        R"({"status":"failed","job_id":"job-1","stage":"astra",)"
        R"("error":{"stage":"astra","code":"MODEL_REFUSAL","message":"Astra declined the request"}})";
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
