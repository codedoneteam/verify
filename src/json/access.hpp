#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <boost/json.hpp>

namespace verify::json {

using Value = boost::json::value;
using Object = boost::json::object;
using Array = boost::json::array;

/// Returns the member `key` of `parent`, or a null value when `parent` is not an object or has no
/// such member. The reference stays valid as long as `parent` does.
[[nodiscard]] const Value& member(const Value& parent, std::string_view key);

/// Returns the content of a string value, or an empty string for any other kind of value.
[[nodiscard]] std::string text(const Value& value);

/// Shorthand for `text(member(parent, key))`.
[[nodiscard]] std::string text_member(const Value& parent, std::string_view key);

/// Returns the elements of an array value, or an empty array for any other kind of value.
[[nodiscard]] const Array& items(const Value& value);

/// Returns a non-negative integer value, or 0 for anything else (negative numbers included).
[[nodiscard]] std::uint64_t unsigned_number(const Value& value) noexcept;

}  // namespace verify::json
