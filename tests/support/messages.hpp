#pragma once

#include <string_view>

#include "json/access.hpp"

namespace verify::test_support {

/// The arguments of a valid `review_answer` call: a question and an answer, nothing else.
[[nodiscard]] json::Object valid_review_arguments();

/// A `tools/call` request of tool `name` with `arguments`.
[[nodiscard]] json::Value tool_call(std::string_view name, json::Value arguments, int id = 1);

}  // namespace verify::test_support
