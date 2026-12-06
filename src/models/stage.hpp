#pragma once

#include <cstdint>
#include <string_view>

namespace verify::models {

/// The steps of one review, including the two concurrent critiques.
enum class Stage : std::uint8_t { Critique, Astra, Luna, Validation };

/// Stable name of `stage`, used in MCP results and in diagnostics.
[[nodiscard]] std::string_view stage_name(Stage stage) noexcept;

}  // namespace verify::models
