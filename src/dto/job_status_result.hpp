#pragma once

#include <chrono>
#include <string>

#include "json/access.hpp"
#include "models/job_status.hpp"

namespace verify::dto {






struct JobStatusResult {
    models::JobState state{models::JobState::Pending};
    std::string job_id;
    std::string stage;
    std::chrono::seconds elapsed{0};
    std::string final_answer;
    std::string error_code;
    std::string error_message;


    [[nodiscard]] static JobStatusResult from_status(const models::JobStatus& status);


    [[nodiscard]] json::Object to_json() const;
};

}
