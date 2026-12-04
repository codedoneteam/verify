#include "dto/tool_result.hpp"

#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::dto::ToolResult;
using verify::json::Value;
using verify::test_support::parse;

TEST_CASE("ToolResult: to_json carries the text as a content block and the error flag") {
    const ToolResult result{.text = "fine", .is_error = false, .structured = std::nullopt};

    expect_eq(
        Value(result.to_json()),
        parse(R"({"content":[{"type":"text","text":"fine"}],"isError":false})"),
        "result");
}

TEST_CASE("ToolResult: to_json adds the structured content when there is some") {
    const ToolResult result{
        .text = "fine", .is_error = false, .structured = parse(R"({"a":1})").as_object()};

    expect_eq(
        Value(result.to_json()),
        parse(
            R"({"content":[{"type":"text","text":"fine"}],"isError":false,"structuredContent":{"a":1}})"),
        "result");
}

TEST_CASE("ToolResult: error tells the client that its call failed and why") {
    const ToolResult result = ToolResult::error("job_id must be a string");

    expect_eq(
        Value(result.to_json()),
        parse(R"({"content":[{"type":"text","text":"job_id must be a string"}],"isError":true})"),
        "result");
}

}  // namespace
