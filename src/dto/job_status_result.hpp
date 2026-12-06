#pragma once

#include <chrono>
#include <string>

#include "json/access.hpp"
#include "models/job_status.hpp"

namespace verify::dto {

/// How `review_answer` and `get_review` report a job.
///
/// A finished job shows only its final answer as text; a pending or failed job shows its status
/// as JSON, so that the client sees the stage, the retry interval or the reason. The same data is
/// always available as structured content.
struct JobStatusResult {
    models::JobState state{models::JobState::Pending};
    std::string job_id;
    std::string stage;
    std::chrono::seconds elapsed{0};  ///< Pending jobs only.
    std::string final_answer;         ///< Completed jobs only.
    std::string error_code;           ///< Failed jobs only.
    std::string error_message;        ///< Failed jobs only.

    /// Takes over what the client needs to know about `status`.
    [[nodiscard]] static JobStatusResult from_status(const models::JobStatus& status);

    /// The whole tool result, including its text and its error flag.
    [[nodiscard]] json::Object to_json() const;
};

}  // namespace verify::dto
