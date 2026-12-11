#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <boost/json.hpp>

namespace verify::json {

using Value = boost::json::value;
using Object = boost::json::object;
using Array = boost::json::array;



[[nodiscard]] const Value& member(const Value& parent, std::string_view key);


[[nodiscard]] std::string text(const Value& value);


[[nodiscard]] std::string text_member(const Value& parent, std::string_view key);


[[nodiscard]] const Array& items(const Value& value);


[[nodiscard]] std::uint64_t unsigned_number(const Value& value) noexcept;

}
