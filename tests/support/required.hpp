#pragma once

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace verify::test_support {

/// The value of `value`. An empty optional fails the test with a message that says what was
/// missing, instead of leaving the test to dereference nothing.
/// @throws std::logic_error when `value` is empty.
template <typename Value>
[[nodiscard]] const Value& required(const std::optional<Value>& value, std::string_view what) {
    if (!value.has_value()) {
        throw std::logic_error("missing: " + std::string(what));
    }
    return *value;
}

}  // namespace verify::test_support
