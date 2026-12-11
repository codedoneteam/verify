#pragma once

#include <cstdint>
#include <string_view>

namespace verify::models {


enum class Provider : std::uint8_t { Claude, OpenAI, DeepSeek, Gemini };


[[nodiscard]] std::string_view provider_name(Provider provider) noexcept;

}
