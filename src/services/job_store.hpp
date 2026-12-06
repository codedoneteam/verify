#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <variant>

#include "models/job_rejection.hpp"
#include "models/job_status.hpp"
#include "models/review_input.hpp"
#include "models/stage.hpp"
#include "services/review_pipeline.hpp"

namespace verify::services {

/// The outcome of asking for a review: the job that serves the request, or why there is none.
using StartResult = std::variant<models::JobStatus, models::JobRejection>;

/// Keeps the review jobs of this process in memory; they are lost when the process ends.
///
/// Every review is paid, so only one runs at a time. A request whose content equals the running
/// job, or whose `request_id` belongs to a known job, joins that job instead of starting another:
/// a repeated delivery never costs twice. Jobs are kept for 24 hours, at most eight of them.
///
/// Not thread-safe: call it from one thread. Only the reviews themselves run on worker threads.
class JobStore {
public:
    using Clock = std::function<std::chrono::steady_clock::time_point()>;

    /// A short initial wait gives the client a job ID before it starts long polling.
    static constexpr std::chrono::seconds kDefaultWait{30};

    explicit JobStore(
        const ReviewPipeline& pipeline,
        std::chrono::milliseconds wait = kDefaultWait,
        Clock clock = [] { return std::chrono::steady_clock::now(); });

    /// Allows the initial request and subsequent polls to have separate wait budgets.
    JobStore(
        const ReviewPipeline& pipeline,
        std::chrono::milliseconds start_wait,
        std::chrono::milliseconds poll_wait,
        Clock clock = [] { return std::chrono::steady_clock::now(); });

    JobStore(const JobStore&) = delete;
    JobStore& operator=(const JobStore&) = delete;
    JobStore(JobStore&&) = delete;
    JobStore& operator=(JobStore&&) = delete;
    ~JobStore() = default;

    /// Starts a review, or joins the job that already serves this request.
    [[nodiscard]] StartResult start(models::ReviewInput input);

    /// Current status of a job; empty when the job is unknown, expired or was evicted.
    [[nodiscard]] std::optional<models::JobStatus> poll(const std::string& job_id);

private:
    using TimePoint = std::chrono::steady_clock::time_point;

    struct Job {
        std::shared_future<std::string> result;
        std::shared_ptr<std::atomic<models::Stage>> stage;
        models::ReviewInput input;
        TimePoint created;
    };

    [[nodiscard]] static bool is_finished(const Job& job);
    [[nodiscard]] models::JobStatus status_of(
        const std::string& job_id, const Job& job, std::chrono::milliseconds wait) const;
    void discard_expired(TimePoint now);
    void evict_oldest_if_full();
    [[nodiscard]] StartResult launch(models::ReviewInput input, TimePoint now);

    const ReviewPipeline& pipeline_;
    std::chrono::milliseconds start_wait_;
    std::chrono::milliseconds poll_wait_;
    Clock clock_;
    std::map<std::string, Job> jobs_;
};

}  // namespace verify::services
