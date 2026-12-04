#include "dto/protocol_version.hpp"

#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::dto::is_legacy_protocol_version;
using verify::dto::is_supported_protocol_version;
using verify::dto::supported_protocol_versions;
using verify::json::Value;
using verify::test_support::parse;

TEST_CASE("is_legacy_protocol_version: accepts the three legacy versions and nothing else") {
    struct Case {
        const char* version;
        bool expected;
    };
    const Case cases[] = {
        {"2025-03-26", true},
        {"2025-06-18", true},
        {"2025-11-25", true},
        {"2026-07-28", false},
        {"2024-11-05", false},
        {"2025-11-26", false},
        {" 2025-11-25", false},
        {"", false},
    };

    for (const Case& test : cases) {
        expect_eq(is_legacy_protocol_version(test.version), test.expected, test.version);
    }
}

TEST_CASE("is_supported_protocol_version: accepts the legacy versions and the modern one") {
    struct Case {
        const char* version;
        bool expected;
    };
    const Case cases[] = {
        {"2025-03-26", true},
        {"2025-06-18", true},
        {"2025-11-25", true},
        {"2026-07-28", true},
        {"2026-07-29", false},
        {"1999-01-01", false},
        {"", false},
    };

    for (const Case& test : cases) {
        expect_eq(is_supported_protocol_version(test.version), test.expected, test.version);
    }
}

TEST_CASE("supported_protocol_versions: lists every version, newest first") {
    expect_eq(
        Value(supported_protocol_versions()),
        parse(R"(["2026-07-28","2025-11-25","2025-06-18","2025-03-26"])"),
        "versions");
}

}  // namespace
