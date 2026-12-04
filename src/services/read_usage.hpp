#pragma once

#include "json/access.hpp"
#include "models/usage.hpp"

namespace verify::services {

/// Reads the counters of the `usage` object of a provider's response: input and output tokens, and
/// the web searches that Claude reports. A counter that is missing or not a number counts as zero.
[[nodiscard]] models::Usage read_usage(const json::Value& usage);

}  // namespace verify::services
