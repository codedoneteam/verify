#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace verify::models {


enum class Role : std::uint8_t { User, Assistant };


[[nodiscard]] std::string_view role_name(Role role) noexcept;


[[nodiscard]] std::optional<Role> parse_role(std::string_view name) noexcept;

}
