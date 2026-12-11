#include "models/role.hpp"

#include <optional>

#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::models::parse_role;
using verify::models::Role;
using verify::models::role_name;

TEST_CASE("parse_role: accepts exactly the lowercase wire names") {
    expect_eq(parse_role("user"), std::optional<Role>(Role::User), "user");
    expect_eq(parse_role("assistant"), std::optional<Role>(Role::Assistant), "assistant");
}

TEST_CASE("parse_role: rejects other spellings and unknown roles") {
    const char* const names[] = {"", "User", "ASSISTANT", "system", "tool", " user", "user "};

    for (const char* name : names) {
        expect_eq(parse_role(name), std::nullopt, name);
    }
}

TEST_CASE("role_name: gives the wire name that parse_role reads back") {
    expect_eq(role_name(Role::User), "user", "user");
    expect_eq(role_name(Role::Assistant), "assistant", "assistant");
    expect_eq(
        parse_role(role_name(Role::Assistant)), std::optional<Role>(Role::Assistant), "round trip");
}

TEST_CASE("role_name: falls back to unknown for a value outside the enumeration") {
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): an invalid value is the point
    const Role invalid = static_cast<Role>(99);

    expect_eq(role_name(invalid), "unknown", "role 99");
}

}  // namespace
