#pragma once

#include <stdexcept>

namespace verify::models {

/// A request from the client breaks a rule. what() is written for the client and is returned to it
/// as the text of a tool error.
struct InvalidInput : std::runtime_error {
    using std::runtime_error::runtime_error;
};

}  // namespace verify::models
