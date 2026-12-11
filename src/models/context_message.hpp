#pragma once

#include <string>

#include "models/role.hpp"

namespace verify::models {


struct ContextMessage {
    Role role{Role::User};
    std::string content;

    bool operator==(const ContextMessage&) const = default;
};

}
