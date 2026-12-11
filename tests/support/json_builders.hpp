#pragma once

#include <string_view>

#include "json/access.hpp"

namespace verify::test_support {

/// Parses JSON text; a typo in a test fails loudly instead of yielding null.
[[nodiscard]] json::Value parse(std::string_view text);

/// A copy of `object` with `key` set to `value`. Tests state only what differs from the default.
[[nodiscard]] json::Object with(json::Object object, std::string_view key, json::Value value);

/// A copy of `object` without `key`.
[[nodiscard]] json::Object without(json::Object object, std::string_view key);

}  // namespace verify::test_support
