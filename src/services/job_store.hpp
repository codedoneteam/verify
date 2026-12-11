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


using StartResult = std::variant<models::JobStatus, models::JobRejection>;








class JobStore {
public:
    using Clock = std::function<std::chrono::steady_clock::time_point()>;


    static constexpr std::chrono::seconds kDefaultWait{30};

    explicit JobStore(
        const ReviewPipeline& pipeline,
        std::chrono::milliseconds wait = kDefaultWait,
        Clock clock = [] { return std::chrono::steady_clock::now(); });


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


    [[nodiscard]] StartResult start(models::ReviewInput input);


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

}
