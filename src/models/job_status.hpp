#pragma once

#include <chrono>
#include <cstdint>
#include <string>

#include "models/stage.hpp"

namespace verify::models {

enum class JobState : std::uint8_t { Pending, Completed, Failed };


struct JobStatus {
    JobState state{JobState::Pending};
    std::string job_id;
    Stage stage{Stage::Critique};
    std::chrono::seconds elapsed{0};
    std::string final_answer;
    std::string error_code;
    std::string error_message;
};

}
