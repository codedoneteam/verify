#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace verify::models {

/// Who wrote a message of the conversation.
enum class Role : std::uint8_t { User, Assistant };

/// Wire name of `role`: "user" or "assistant".
[[nodiscard]] std::string_view role_name(Role role) noexcept;

/// Parses a wire name. Only the exact lowercase names are accepted.
[[nodiscard]] std::optional<Role> parse_role(std::string_view name) noexcept;

}  // namespace verify::models
