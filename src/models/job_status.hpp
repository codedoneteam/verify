#pragma once

#include <chrono>
#include <cstdint>
#include <string>

#include "models/stage.hpp"

namespace verify::models {

enum class JobState : std::uint8_t { Pending, Completed, Failed };

/// What a client learns about a review job at one moment.
struct JobStatus {
    JobState state{JobState::Pending};
    std::string job_id;
    Stage stage{Stage::Critique};     ///< The running stage, or the one that finished or failed.
    std::chrono::seconds elapsed{0};  ///< How long the job has run; set while it is pending.
    std::string final_answer;         ///< Set when the job is completed.
    std::string error_code;           ///< Set when the job failed.
    std::string error_message;        ///< Set when the job failed.
};

}  // namespace verify::models
