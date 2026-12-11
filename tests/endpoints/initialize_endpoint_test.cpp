#include "endpoints/initialize_endpoint.hpp"

#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::endpoints::InitializeEndpoint;
using verify::json::member;
using verify::json::text_member;
using verify::json::Value;
using verify::test_support::parse;

TEST_CASE("InitializeEndpoint: handle agrees to the legacy versions a client asks for") {
    const char* const versions[] = {"2025-03-26", "2025-06-18", "2025-11-25"};

    for (const char* version : versions) {
        const Value params = parse(std::string(R"({"protocolVersion":")") + version + R"("})");

        const Value result = InitializeEndpoint::handle(params);

        expect_eq(text_member(result, "protocolVersion"), version, version);
    }
}

TEST_CASE("InitializeEndpoint: handle offers the newest legacy version for any other request") {
    struct Case {
        const char* label;
        const char* params;
    };
    const Case cases[] = {
        {"older version", R"({"protocolVersion":"2024-11-05"})"},
        {"empty version", R"({"protocolVersion":""})"},
        {"modern version, which has no handshake", R"({"protocolVersion":"2026-07-28"})"},
        {"version not text", R"({"protocolVersion":5})"},
        {"no version", "{}"},
        {"no params", "null"},
    };

    for (const Case& test : cases) {
        const Value result = InitializeEndpoint::handle(parse(test.params));

        expect_eq(text_member(result, "protocolVersion"), "2025-11-25", test.label);
    }
}

TEST_CASE("InitializeEndpoint: handle answers with the capabilities and the server identity") {
    const Value result = InitializeEndpoint::handle(parse("{}"));

    expect_eq(member(result, "capabilities"), parse(R"({"tools":{}})"), "capabilities");
    expect_eq(text_member(member(result, "serverInfo"), "name"), "Verify", "server name");
}

}  // namespace
