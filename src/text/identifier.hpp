#pragma once

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace verify::text {

/// The longest text `is_identifier` accepts; the identifiers of the providers, such as
/// `rate_limit_exceeded`, are shorter.
inline constexpr std::size_t kMaxIdentifierLength = 40;

/// True for a plain identifier such as `overloaded_error`: lower-case ASCII letters, digits and
/// underscores, not empty and not longer than `kMaxIdentifierLength`. Text that passes cannot carry
/// a sentence, which is why an identifier of a provider may be repeated and its message may not.
[[nodiscard]] constexpr bool is_identifier(std::string_view value) noexcept {
    return !value.empty() && value.size() <= kMaxIdentifierLength &&
           std::ranges::all_of(value, [](char letter) {
               return (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') ||
                      letter == '_';
           });
}

}  // namespace verify::text
