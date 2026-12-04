#pragma once

#include "models/config.hpp"

namespace verify::test_support {

/// A configuration with fixed fake keys and short prompts. Nothing in it is a real credential.
[[nodiscard]] models::Config make_config();

}  // namespace verify::test_support
