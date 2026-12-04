#include "models/role.hpp"

namespace verify::models {

std::string_view role_name(Role role) noexcept {
    switch (role) {
        case Role::User:
            return "user";
        case Role::Assistant:
            return "assistant";
    }
    return "unknown";
}

std::optional<Role> parse_role(std::string_view name) noexcept {
    if (name == "user") {
        return Role::User;
    }
    if (name == "assistant") {
        return Role::Assistant;
    }
    return std::nullopt;
}

}  // namespace verify::models
