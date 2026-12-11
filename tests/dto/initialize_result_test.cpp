#include "dto/initialize_result.hpp"

#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_contains;
using mini_test::expect_eq;
using verify::dto::InitializeResult;
using verify::json::member;
using verify::json::text_member;
using verify::json::Value;
using verify::test_support::parse;

TEST_CASE("InitializeResult: to_json reports the version and the tools capability") {
    const Value result = InitializeResult{.protocol_version = "2025-06-18"}.to_json();

    expect_eq(text_member(result, "protocolVersion"), "2025-06-18", "protocol version");
    expect_eq(member(result, "capabilities"), parse(R"({"tools":{}})"), "capabilities");
}

TEST_CASE("InitializeResult: to_json says who answers and how to use the tools") {
    const Value result = InitializeResult{.protocol_version = "2025-06-18"}.to_json();

    expect_eq(text_member(member(result, "serverInfo"), "name"), "Verify", "server name");
    expect_contains(text_member(result, "instructions"), "review_answer", "instructions");
    expect_contains(text_member(result, "instructions"), "get_review", "instructions");
}

}  // namespace
