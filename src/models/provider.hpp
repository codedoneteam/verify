#pragma once

#include <cstdint>
#include <string_view>

namespace verify::models {

/// The model provider a request goes to.
enum class Provider : std::uint8_t { Claude, OpenAI };

/// Name of `provider` as it appears in error messages and diagnostics.
[[nodiscard]] std::string_view provider_name(Provider provider) noexcept;

}  // namespace verify::models
