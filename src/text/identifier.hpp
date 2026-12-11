#pragma once

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace verify::text {



inline constexpr std::size_t kMaxIdentifierLength = 40;




[[nodiscard]] constexpr bool is_identifier(std::string_view value) noexcept {
    return !value.empty() && value.size() <= kMaxIdentifierLength &&
           std::ranges::all_of(value, [](char letter) {
               return (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') ||
                      letter == '_';
           });
}

}
