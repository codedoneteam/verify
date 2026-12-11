#pragma once

#include <string>

#include "models/job_status.hpp"
#include "services/job_store.hpp"

namespace verify::test_support {

/// Polls `job_id` until the job has finished and returns its final status. It gives up after ten
/// seconds of real time, so that a review that never ends fails the test instead of hanging it;
/// the last status is then returned and fails the checks of the test itself.
///
/// Each poll waits inside the job store for as long as the store was told to wait. A store that
/// does not wait is polled in a loop that yields between polls.
[[nodiscard]] models::JobStatus await_job(services::JobStore& jobs, const std::string& job_id);

}  // namespace verify::test_support
