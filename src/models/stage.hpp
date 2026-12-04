#pragma once

#include <cstdint>
#include <string_view>

namespace verify::models {

/// The steps of one review, in the order they run.
enum class Stage : std::uint8_t { Research, Critique, Astra, Validation };

/// Stable name of `stage`, used in MCP results and in diagnostics.
[[nodiscard]] std::string_view stage_name(Stage stage) noexcept;

}  // namespace verify::models
