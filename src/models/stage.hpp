#pragma once

#include <cstdint>
#include <string_view>

namespace verify::models {


enum class Stage : std::uint8_t { Critique, DeepSeek, Gemini, Luna, Validation };


[[nodiscard]] std::string_view stage_name(Stage stage) noexcept;

}
