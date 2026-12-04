#include "dto/initialize_request.hpp"

#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::dto::InitializeRequest;
using verify::test_support::parse;

TEST_CASE("InitializeRequest: from_json reads the protocol version the client named") {
    const InitializeRequest request = InitializeRequest::from_json(
        parse(R"({"protocolVersion":"2025-06-18","capabilities":{}})"));

    expect_eq(request.protocol_version, "2025-06-18", "protocol version");
}

TEST_CASE("InitializeRequest: from_json leaves the version empty when none or no text was named") {
    struct Case {
        const char* label;
        const char* params;
    };
    const Case cases[] = {
        {"empty object", "{}"},
        {"null", "null"},
        {"array", "[]"},
        {"string", R"("x")"},
        {"number version", R"({"protocolVersion":5})"},
        {"null version", R"({"protocolVersion":null})"},
    };

    for (const Case& test : cases) {
        expect_eq(
            InitializeRequest::from_json(parse(test.params)).protocol_version, "", test.label);
    }
}

}  // namespace
