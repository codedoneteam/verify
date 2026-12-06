#include "services/job_store.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <random>
#include <sstream>
#include <utility>

#include "models/failure.hpp"

namespace verify::services {
namespace {

constexpr std::size_t kMaxJobs = 8;
constexpr std::chrono::hours kJobLifetime{24};

/// An unpredictable id: jobs of one trusted workspace must not be guessable from each other.
std::string random_job_id() {
    std::random_device device;
    std::ostringstream id;
    id << std::hex << std::setfill('0');
    for (int part = 0; part < 4; ++part) {
        id << std::setw(8) << static_cast<std::uint32_t>(device());
    }
    return id.str();
}

}  // namespace

JobStore::JobStore(const ReviewPipeline& pipeline, std::chrono::milliseconds wait, Clock clock)
    : JobStore(pipeline, wait, wait, std::move(clock)) {}

JobStore::JobStore(
    const ReviewPipeline& pipeline,
    std::chrono::milliseconds start_wait,
    std::chrono::milliseconds poll_wait,
    Clock clock)
    : pipeline_(pipeline),
      start_wait_(start_wait),
      poll_wait_(poll_wait),
      clock_(std::move(clock)) {}

StartResult JobStore::start(models::ReviewInput input) {
    const TimePoint now = clock_();
    discard_expired(now);
    if (!input.request_id().empty()) {
        const auto known = std::ranges::find_if(jobs_, [&input](const auto& entry) {
            return entry.second.input.request_id() == input.request_id();
        });
        if (known != jobs_.end()) {
            if (!known->second.input.same_content(input)) {
                return models::JobRejection::RequestIdReused;
            }
            return status_of(known->first, known->second, start_wait_);
        }
    }
    const auto running =
        std::ranges::find_if(jobs_, [](const auto& entry) { return !is_finished(entry.second); });
    if (running != jobs_.end()) {
        if (!running->second.input.same_content(input)) {
            return models::JobRejection::AnotherReviewRunning;
        }
        return status_of(running->first, running->second, start_wait_);
    }
    evict_oldest_if_full();
    return launch(std::move(input), now);
}

std::optional<models::JobStatus> JobStore::poll(const std::string& job_id) {
    discard_expired(clock_());
    const auto job = jobs_.find(job_id);
    if (job == jobs_.end()) {
        return std::nullopt;
    }
    return status_of(job->first, job->second, poll_wait_);
}

bool JobStore::is_finished(const Job& job) {
    return job.result.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

/// Waits up to `wait` for a running job, then reports what is known about it.
models::JobStatus JobStore::status_of(
    const std::string& job_id, const Job& job, std::chrono::milliseconds wait) const {
    models::JobStatus status;
    status.job_id = job_id;
    if (job.result.wait_for(wait) != std::future_status::ready) {
        status.stage = job.stage->load();
        status.elapsed = std::chrono::duration_cast<std::chrono::seconds>(clock_() - job.created);
        return status;
    }
    try {
        status.final_answer = job.result.get();
        status.state = models::JobState::Completed;
        status.stage = models::Stage::Validation;
    } catch (const models::Failure& failure) {
        status.state = models::JobState::Failed;
        status.stage = failure.stage;
        status.error_code = failure.code;
        status.error_message = failure.what();
    } catch (...) {
        status.state = models::JobState::Failed;
        status.stage = job.stage->load();
        status.error_code = "INTERNAL_ERROR";
        status.error_message = "Review failed";
    }
    return status;
}

void JobStore::discard_expired(TimePoint now) {
    std::erase_if(jobs_, [now](const auto& entry) {
        return is_finished(entry.second) && now - entry.second.created > kJobLifetime;
    });
}

void JobStore::evict_oldest_if_full() {
    if (jobs_.size() < kMaxJobs) {
        return;
    }
    const auto oldest =
        std::ranges::min_element(jobs_, {}, [](const auto& entry) { return entry.second.created; });
    jobs_.erase(oldest);
}

StartResult JobStore::launch(models::ReviewInput input, TimePoint now) {
    std::string id = random_job_id();
    while (jobs_.contains(id)) {
        id = random_job_id();
    }
    auto stage = std::make_shared<std::atomic<models::Stage>>(models::Stage::Critique);
    std::shared_future<std::string> result =
        std::async(std::launch::async, [pipeline = &pipeline_, input, stage] {
            return pipeline->review(input, [stage](models::Stage next) { stage->store(next); });
        }).share();
    const auto job = jobs_
                         .emplace(
                             id,
                             Job{
                                 .result = std::move(result),
                                 .stage = std::move(stage),
                                 .input = std::move(input),
                                 .created = now,
                             })
                         .first;
    return status_of(job->first, job->second, start_wait_);
}

}  // namespace verify::services
