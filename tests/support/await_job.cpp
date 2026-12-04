#include "support/await_job.hpp"

#include <chrono>
#include <optional>
#include <thread>

namespace verify::test_support {
namespace {

constexpr std::chrono::seconds kGiveUpAfter{10};

}  // namespace

models::JobStatus await_job(services::JobStore& jobs, const std::string& job_id) {
    const auto deadline = std::chrono::steady_clock::now() + kGiveUpAfter;
    models::JobStatus last;
    while (std::chrono::steady_clock::now() < deadline) {
        const std::optional<models::JobStatus> status = jobs.poll(job_id);
        if (!status) {
            break;
        }
        last = *status;
        if (last.state != models::JobState::Pending) {
            break;
        }
        std::this_thread::yield();
    }
    return last;
}

}  // namespace verify::test_support
