#pragma once

#include <string>

#include "models/role.hpp"

namespace verify::models {

/// One earlier message of the conversation that the question may depend on.
struct ContextMessage {
    Role role{Role::User};
    std::string content;

    bool operator==(const ContextMessage&) const = default;
};

}  // namespace verify::models
