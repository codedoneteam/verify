#include "services/job_store.hpp"

#include <chrono>
#include <future>
#include <optional>
#include <regex>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "models/job_rejection.hpp"
#include "models/job_status.hpp"
#include "models/review_input.hpp"
#include "services/review_pipeline.hpp"
#include "support/await_job.hpp"
#include "support/cerr_capture.hpp"
#include "support/fake_post.hpp"
#include "support/gate.hpp"
#include "support/gated_post.hpp"
#include "support/json_builders.hpp"
#include "support/manual_clock.hpp"
#include "support/provider_replies.hpp"
#include "support/required.hpp"
#include "support/review_script.hpp"
#include "support/test.hpp"
#include "support/test_config.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using verify::models::JobRejection;
using verify::models::JobState;
using verify::models::JobStatus;
using verify::models::ReviewInput;
using verify::models::Stage;
using verify::services::JobStore;
using verify::services::PostRequest;
using verify::services::ReviewPipeline;
using verify::services::StartResult;
using verify::test_support::await_job;
using verify::test_support::CerrCapture;
using verify::test_support::external_search_reply;
using verify::test_support::fable_reply;
using verify::test_support::FakePost;
using verify::test_support::Gate;
using verify::test_support::hold_next_call;
using verify::test_support::make_config;
using verify::test_support::ManualClock;
using verify::test_support::parse;
using verify::test_support::required;
using verify::test_support::gemini_reply;
using verify::test_support::responses_reply;
using verify::test_support::kScriptedReview;
using verify::test_support::script_successful_review;

constexpr std::chrono::milliseconds kNoWait{0};
constexpr std::chrono::milliseconds kLongWait{10000};

using SteadyClock = ManualClock<std::chrono::steady_clock>;

ReviewInput input(const std::string& question = "Question", const std::string& request_id = "") {
    return ReviewInput(question, "Nine planets", {}, true, request_id);
}

/// The status of a start that was accepted; a rejection fails the test.
JobStatus accepted(const StartResult& result) {
    const JobStatus* status = std::get_if<JobStatus>(&result);
    if (status == nullptr) {
        throw std::logic_error("the review was rejected");
    }
    return *status;
}

/// The reason of a start that was rejected; an accepted one fails the test.
JobRejection rejected(const StartResult& result) {
    const JobRejection* rejection = std::get_if<JobRejection>(&result);
    if (rejection == nullptr) {
        throw std::logic_error("the review was accepted");
    }
    return *rejection;
}

TEST_CASE("JobStore: start reports a quick review as completed with its answer") {
    const CerrCapture quiet;
    FakePost post;
    script_successful_review(post, "Eight planets.");
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kLongWait);

    const JobStatus status = accepted(jobs.start(input()));

    expect(status.state == JobState::Completed, "completed");
    expect_eq(status.final_answer, kScriptedReview, "final answer");
    expect(status.stage == Stage::Validation, "stage");
    expect_eq(post.call_count(), 6U, "requests");
}

TEST_CASE("JobStore: start gives the job an id of 32 hexadecimal digits") {
    const CerrCapture quiet;
    FakePost post;
    script_successful_review(post);
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kLongWait);

    const JobStatus status = accepted(jobs.start(input()));

    expect(std::regex_match(status.job_id, std::regex("[0-9a-f]{32}")), status.job_id);
}

TEST_CASE("JobStore: start gives every job an id of its own") {
    const CerrCapture quiet;
    FakePost post;
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kLongWait);
    std::set<std::string> ids;

    for (const char* question : {"one", "two", "three", "four", "five"}) {
        script_successful_review(post);
        ids.insert(accepted(jobs.start(input(question))).job_id);
    }

    expect_eq(ids.size(), 5U, "distinct ids");
}

TEST_CASE("JobStore: start reports a running review as pending and poll follows its stage") {
    const CerrCapture quiet;
    Gate first_call;
    Gate arbitration_reached;
    Gate second_call;
    FakePost post;
    post.respond_with(Stage::Gemini, [&first_call](const PostRequest&) {
        first_call.wait();
        return gemini_reply("facts");
    });
    post.reply(Stage::Gemini, external_search_reply())
        .reply(Stage::Gemini, gemini_reply("critique"));
    post.reply(Stage::DeepSeek, responses_reply("DeepSeek critique"))
        .reply(Stage::Critique, fable_reply("Claude critique"));
    post.respond_with(Stage::Luna, [&arbitration_reached, &second_call](const PostRequest&) {
        arbitration_reached.open();
        second_call.wait();
        return responses_reply("Eight planets.");
    });
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kNoWait);

    const JobStatus started = accepted(jobs.start(input()));
    first_call.open();
    arbitration_reached.wait();
    const JobStatus midway = required(jobs.poll(started.job_id), "the running job");
    second_call.open();
    const JobStatus finished = await_job(jobs, started.job_id);

    expect(started.state == JobState::Pending, "pending at the start");
    expect(started.stage == Stage::Critique, "critiquing at the start");
    expect(midway.state == JobState::Pending, "pending in the middle");
    expect(midway.stage == Stage::Luna, "arbitrating in the middle");
    expect(finished.state == JobState::Completed, "completed at the end");
    expect_eq(finished.job_id, started.job_id, "same job");
}

TEST_CASE("JobStore: start runs the review on a worker thread") {
    const CerrCapture quiet;
    FakePost post;
    std::thread::id worker;
    post.respond_with(Stage::Gemini, [&worker](const PostRequest&) {
        worker = std::this_thread::get_id();
        return gemini_reply("facts");
    });
    post.reply(Stage::Gemini, external_search_reply())
        .reply(Stage::Gemini, gemini_reply("critique"))
        .reply(Stage::DeepSeek, responses_reply("DeepSeek critique"))
        .reply(Stage::Critique, fable_reply("Claude critique"))
        .reply(Stage::Luna, responses_reply("Eight planets."));
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kLongWait);

    static_cast<void>(accepted(jobs.start(input())));

    expect(worker != std::this_thread::get_id(), "another thread");
}

TEST_CASE("JobStore: a poll waits for the same review after start returns pending") {
    const CerrCapture quiet;
    Gate release;
    Gate polling;
    FakePost post;
    post.respond_with(Stage::Gemini, [&release](const PostRequest&) {
        release.wait();
        return gemini_reply("facts");
    });
    post.reply(Stage::Gemini, external_search_reply())
        .reply(Stage::Gemini, gemini_reply("critique"))
        .reply(Stage::DeepSeek, responses_reply("DeepSeek critique"))
        .reply(Stage::Critique, fable_reply("Claude critique"))
        .reply(Stage::Luna, responses_reply("Eight planets."));
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kNoWait, kLongWait);
    const JobStatus started = accepted(jobs.start(input()));

    auto result = std::async(std::launch::async, [&jobs, &started, &polling] {
        polling.open();
        return jobs.poll(started.job_id);
    });
    polling.wait();
    const auto before_release = result.wait_for(std::chrono::milliseconds(50));
    release.open();
    const JobStatus finished = required(result.get(), "the same job");

    expect(started.state == JobState::Pending, "short start returns pending");
    expect(before_release == std::future_status::timeout, "poll waits for the worker");
    expect(finished.state == JobState::Completed, "one poll returns the final result");
    expect_eq(finished.job_id, started.job_id, "same job ID");
    expect(finished.final_answer.ends_with("## Итоговый ответ Astra\n\nEight planets."), "final answer");
    expect_eq(post.call_count(), 6U, "one complete review");
}

TEST_CASE("JobStore: start joins the running job when the same content is sent again") {
    const CerrCapture quiet;
    Gate arrived;
    Gate gate;
    FakePost post;
    hold_next_call(post, arrived, gate);
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kNoWait);
    const JobStatus first = accepted(jobs.start(input()));
    arrived.wait();

    const JobStatus second = accepted(jobs.start(input()));

    expect_eq(second.job_id, first.job_id, "same job");
    expect_eq(post.call_count(), 3U, "only the critics were called");
    gate.open();
    static_cast<void>(await_job(jobs, first.job_id));
}

TEST_CASE("JobStore: start refuses another review while one is running") {
    const CerrCapture quiet;
    Gate arrived;
    Gate gate;
    FakePost post;
    hold_next_call(post, arrived, gate);
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kNoWait);
    const JobStatus first = accepted(jobs.start(input("Question")));
    arrived.wait();

    const StartResult second = jobs.start(input("A different question"));

    expect(rejected(second) == JobRejection::AnotherReviewRunning, "another review is running");
    expect_eq(post.call_count(), 3U, "only the critics were called");
    gate.open();
    static_cast<void>(await_job(jobs, first.job_id));
}

TEST_CASE("JobStore: start returns the stored job for a known request id without a new review") {
    const CerrCapture quiet;
    FakePost post;
    script_successful_review(post);
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kLongWait);
    const JobStatus first = accepted(jobs.start(input("Question", "operation-1")));

    const JobStatus again = accepted(jobs.start(input("Question", "operation-1")));

    expect_eq(again.job_id, first.job_id, "same job");
    expect(again.state == JobState::Completed, "completed");
    expect_eq(post.call_count(), 6U, "no new requests");
}

TEST_CASE("JobStore: start rejects a known request id that comes with other content") {
    const CerrCapture quiet;
    FakePost post;
    script_successful_review(post);
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kLongWait);
    static_cast<void>(accepted(jobs.start(input("Question", "operation-1"))));

    const StartResult again = jobs.start(input("Other question", "operation-1"));

    expect(rejected(again) == JobRejection::RequestIdReused, "request id reused");
    expect_eq(post.call_count(), 6U, "no new requests");
}

TEST_CASE("JobStore: start answers a known request id even while another review is running") {
    const CerrCapture quiet;
    Gate arrived;
    Gate gate;
    FakePost post;
    script_successful_review(post);
    hold_next_call(post, arrived, gate);
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kNoWait);
    const JobStatus finished =
        await_job(jobs, accepted(jobs.start(input("Question", "operation-1"))).job_id);
    const JobStatus running = accepted(jobs.start(input("Another question")));

    const JobStatus again = accepted(jobs.start(input("Question", "operation-1")));

    expect_eq(again.job_id, finished.job_id, "the stored job, not the running one");
    expect(again.state == JobState::Completed, "completed");
    gate.open();
    static_cast<void>(await_job(jobs, running.job_id));
}

TEST_CASE(
    "JobStore: start begins a new review for finished content that has no matching request id") {
    const CerrCapture quiet;
    FakePost post;
    script_successful_review(post);
    script_successful_review(post);
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kLongWait);
    const JobStatus first = accepted(jobs.start(input("Question")));

    const JobStatus second = accepted(jobs.start(input("Question")));

    expect(second.job_id != first.job_id, "a new job");
    expect_eq(post.call_count(), 12U, "a second paid review");
}

TEST_CASE("JobStore: poll reports a finished job again without a new review") {
    const CerrCapture quiet;
    FakePost post;
    script_successful_review(post, "Eight planets.");
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kLongWait);
    const JobStatus started = accepted(jobs.start(input()));

    const std::optional<JobStatus> first = jobs.poll(started.job_id);
    const std::optional<JobStatus> second = jobs.poll(started.job_id);

    expect(first.has_value() && second.has_value(), "both polls found the job");
    expect_eq(required(second, "the second poll").final_answer, kScriptedReview, "answer");
    expect_eq(post.call_count(), 6U, "no new requests");
}

TEST_CASE("JobStore: poll knows nothing of an id it never gave out") {
    FakePost post;
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kNoWait);

    expect(!jobs.poll("no-such-job").has_value(), "unknown id");
    expect(!jobs.poll("").has_value(), "empty id");
}

TEST_CASE("JobStore: a failed review reports its stage, code and message") {
    const CerrCapture quiet;
    FakePost post;
    const auto refusal = parse(
        R"({"status":"completed","output":[{"type":"message","content":[{"type":"refusal","refusal":"no"}]}]})");
    post.fail(Stage::Gemini, "HTTP_401").fail(Stage::Gemini, "HTTP_429");
    post.fail(Stage::Critique, "HTTP_401").fail(Stage::Critique, "HTTP_429");
    post.reply(Stage::DeepSeek, refusal).reply(Stage::DeepSeek, refusal);
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kLongWait);

    const JobStatus status = accepted(jobs.start(input()));

    expect(status.state == JobState::Failed, "failed");
    expect(status.stage == Stage::Critique, "stage");
    expect_eq(status.error_code, "ALL_CRITIQUES_FAILED", "code");
    expect_eq(status.error_message, "All critiques failed", "message");
}

TEST_CASE("JobStore: a nonstandard critic exception allows the remaining critics to finish") {
    const CerrCapture quiet;
    FakePost post;
    const auto respond = [](const PostRequest&) -> verify::json::Value {
        // NOLINTNEXTLINE(bugprone-std-exception-baseclass): not being a std::exception is the point
        throw 42;
    };
    post.respond_with(Stage::Gemini, respond).respond_with(Stage::Gemini, respond);
    script_successful_review(post);
    const ReviewPipeline pipeline(make_config(), post.function());
    JobStore jobs(pipeline, kLongWait);

    const JobStatus status = accepted(jobs.start(input()));

    expect(status.state == JobState::Completed, "remaining critics completed the job");
    expect(status.stage == Stage::Validation, "finished stage");
    expect(status.final_answer.find("## Критика Gemini") == std::string::npos, "omits Gemini");
    expect(status.final_answer.ends_with("## Итоговый ответ Astra\n\nEight planets."), "synthesis");
}

TEST_CASE("JobStore: start keeps at most eight jobs and drops the oldest") {
    const CerrCapture quiet;
    FakePost post;
    const ReviewPipeline pipeline(make_config(), post.function());
    SteadyClock clock{std::chrono::steady_clock::time_point{}};
    JobStore jobs(pipeline, kLongWait, clock.as_function());
    std::vector<std::string> ids;

    for (int number = 1; number <= 9; ++number) {
        script_successful_review(post);
        ids.push_back(accepted(jobs.start(input("Question " + std::to_string(number)))).job_id);
        clock.advance(std::chrono::seconds(1));
    }

    expect(!jobs.poll(ids[0]).has_value(), "the first job was dropped");
    for (std::size_t kept = 1; kept < ids.size(); ++kept) {
        expect(jobs.poll(ids[kept]).has_value(), "job " + std::to_string(kept + 1) + " is kept");
    }
}

TEST_CASE("JobStore: poll forgets a finished job after 24 hours, not before") {
    const CerrCapture quiet;
    FakePost post;
    script_successful_review(post);
    const ReviewPipeline pipeline(make_config(), post.function());
    SteadyClock clock{std::chrono::steady_clock::time_point{}};
    JobStore jobs(pipeline, kLongWait, clock.as_function());
    const std::string id = accepted(jobs.start(input())).job_id;

    clock.advance(std::chrono::hours(24));
    expect(jobs.poll(id).has_value(), "still known after exactly 24 hours");
    clock.advance(std::chrono::seconds(1));

    expect(!jobs.poll(id).has_value(), "forgotten after 24 hours and a second");
}

TEST_CASE("JobStore: poll never forgets a job that is still running") {
    const CerrCapture quiet;
    Gate arrived;
    Gate gate;
    FakePost post;
    hold_next_call(post, arrived, gate);
    const ReviewPipeline pipeline(make_config(), post.function());
    SteadyClock clock{std::chrono::steady_clock::time_point{}};
    JobStore jobs(pipeline, kNoWait, clock.as_function());
    const std::string id = accepted(jobs.start(input())).job_id;

    clock.advance(std::chrono::hours(48));

    const std::optional<JobStatus> status = jobs.poll(id);
    expect(status.has_value(), "still known");
    expect(required(status, "the job").state == JobState::Pending, "still pending");
    gate.open();
    static_cast<void>(await_job(jobs, id));
}

}  // namespace
