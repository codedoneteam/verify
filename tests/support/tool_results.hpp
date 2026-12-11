#pragma once

#include <string>

#include "json/access.hpp"

namespace verify::test_support {

/// The text a user would read in a tool result: its first content block.
[[nodiscard]] std::string result_text(const json::Value& tool_result);

/// The structured content of a tool result; null when it has none.
[[nodiscard]] json::Value structured_content(const json::Value& tool_result);

/// True when the tool result is flagged as an error.
[[nodiscard]] bool is_error(const json::Value& tool_result);

}  // namespace verify::test_support
