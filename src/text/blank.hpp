#pragma once

#include <string_view>

namespace verify::text {


[[nodiscard]] constexpr bool is_blank(std::string_view value) noexcept {
    return value.find_first_not_of(" \t\r\n") == std::string_view::npos;
}

}
