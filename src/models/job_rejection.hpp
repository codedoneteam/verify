#pragma once

#include <cstdint>

namespace verify::models {

/// Why a review request was not turned into a job.
enum class JobRejection : std::uint8_t {
    AnotherReviewRunning,  ///< One paid review at a time; the running one has other content.
    RequestIdReused,       ///< The request id belongs to a job with other content.
};

}  // namespace verify::models
