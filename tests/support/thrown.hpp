#pragma once

#include <functional>

#include "models/failure.hpp"
#include "services/upstream_error.hpp"

namespace verify::test_support {

/// Runs `action` and returns the Failure it throws, so that a test can look at its stage and code.
/// @throws std::logic_error when `action` throws nothing; the test then fails with that message.
[[nodiscard]] models::Failure failure_of(const std::function<void()>& action);

/// Runs `action` and returns the UpstreamError it throws.
/// @throws std::logic_error when `action` throws nothing; the test then fails with that message.
[[nodiscard]] services::UpstreamError upstream_error_of(const std::function<void()>& action);

}  // namespace verify::test_support
