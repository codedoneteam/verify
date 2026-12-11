#pragma once

#include <stdexcept>
#include <string>
#include <utility>

#include "models/stage.hpp"

namespace verify::models {



struct Failure : std::runtime_error {
    Failure(Stage failed_stage, std::string failure_code, const std::string& message)
        : std::runtime_error(message), stage(failed_stage), code(std::move(failure_code)) {}

    Stage stage;
    std::string code;
};

}
