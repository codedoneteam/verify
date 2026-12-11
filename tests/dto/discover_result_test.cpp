#include "dto/discover_result.hpp"

#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_contains;
using mini_test::expect_eq;
using verify::dto::DiscoverResult;
using verify::json::member;
using verify::json::text_member;
using verify::json::Value;
using verify::test_support::parse;

TEST_CASE("DiscoverResult: to_json lists the supported versions newest first") {
    const Value result = DiscoverResult::to_json();

    expect_eq(
        member(result, "supportedVersions"),
        parse(R"(["2026-07-28","2025-11-25","2025-06-18","2025-03-26"])"),
        "versions");
}

TEST_CASE("DiscoverResult: to_json reports the tools capability and who answers") {
    const Value result = DiscoverResult::to_json();
    const Value& server_info =
        member(member(result, "_meta"), "io.modelcontextprotocol/serverInfo");

    expect_eq(member(result, "capabilities"), parse(R"({"tools":{}})"), "capabilities");
    expect_eq(text_member(server_info, "name"), "Verify", "server name");
    expect_contains(text_member(result, "instructions"), "review_answer", "instructions");
}

}  // namespace
