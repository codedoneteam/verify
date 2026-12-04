#pragma once

#include <string_view>

namespace verify {

/// Release version reported by `--version` and in the MCP server info.
inline constexpr std::string_view kVersion = "3.1.0";

}  // namespace verify
