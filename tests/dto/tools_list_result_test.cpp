#include "dto/tools_list_result.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "models/review_input.hpp"
#include "models/role.hpp"
#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_contains;
using mini_test::expect_eq;
using verify::dto::ToolsListResult;
using verify::json::items;
using verify::json::member;
using verify::json::text_member;
using verify::json::Value;
using verify::models::Role;
using verify::models::role_name;
using verify::test_support::parse;

/// The names of the listed tools, in order.
std::vector<std::string> tool_names() {
    const Value list = ToolsListResult::to_json();
    std::vector<std::string> names;
    for (const Value& candidate : items(member(list, "tools"))) {
        names.push_back(text_member(candidate, "name"));
    }
    return names;
}

/// The tool called `name`; a missing tool is a defect of the test or of the list, not a null.
Value tool(std::string_view name) {
    const Value list = ToolsListResult::to_json();
    for (const Value& candidate : items(member(list, "tools"))) {
        if (text_member(candidate, "name") == name) {
            return candidate;
        }
    }
    throw std::logic_error("no tool named " + std::string(name));
}

Value schema_property(std::string_view tool_name, std::string_view property) {
    return member(member(member(tool(tool_name), "inputSchema"), "properties"), property);
}

TEST_CASE("ToolsListResult: lists review_answer and then get_review") {
    expect_eq(tool_names(), std::vector<std::string>{"review_answer", "get_review"}, "tool names");
}

TEST_CASE("ToolsListResult: review_answer requires a question and an answer and nothing unknown") {
    const Value schema = member(tool("review_answer"), "inputSchema");

    expect_eq(member(schema, "required"), parse(R"(["question","answer"])"), "required");
    expect_eq(member(schema, "additionalProperties"), Value(false), "additionalProperties");
    expect_eq(member(schema, "properties").as_object().size(), 5U, "number of properties");
}

TEST_CASE("ToolsListResult: review_answer advertises the request id limit of the model") {
    const Value request_id = schema_property("review_answer", "request_id");

    expect_eq(
        member(request_id, "maxLength").as_int64(),
        static_cast<std::int64_t>(verify::models::kMaxRequestIdBytes),
        "maxLength");
}

TEST_CASE("ToolsListResult: review_answer accepts exactly the roles the model knows") {
    const Value context_items = member(schema_property("review_answer", "context"), "items");
    const Value roles = member(member(member(context_items, "properties"), "role"), "enum");

    expect_eq(roles, parse(R"(["user","assistant"])"), "role enumeration");
    expect_eq(items(roles).at(0).as_string(), role_name(Role::User), "first role");
    expect_eq(items(roles).at(1).as_string(), role_name(Role::Assistant), "second role");
}

TEST_CASE("ToolsListResult: get_review requires only a job id") {
    const Value schema = member(tool("get_review"), "inputSchema");

    expect_eq(member(schema, "required"), parse(R"(["job_id"])"), "required");
    expect_eq(member(schema, "additionalProperties"), Value(false), "additionalProperties");
}

TEST_CASE("ToolsListResult: review_answer is marked as a paid action on the open world") {
    const Value annotations = member(tool("review_answer"), "annotations");

    expect_eq(
        annotations,
        parse(
            R"({"readOnlyHint":false,"destructiveHint":false,"idempotentHint":false,"openWorldHint":true})"),
        "annotations");
}

TEST_CASE("ToolsListResult: get_review is marked as a read-only, repeatable lookup") {
    const Value annotations = member(tool("get_review"), "annotations");

    expect_eq(
        annotations,
        parse(
            R"({"readOnlyHint":true,"destructiveHint":false,"idempotentHint":true,"openWorldHint":false})"),
        "annotations");
}

TEST_CASE("ToolsListResult: both tools declare that the tunnel, not the tool, authenticates") {
    for (const std::string_view name : {"review_answer", "get_review"}) {
        expect_eq(member(tool(name), "securitySchemes"), parse(R"([{"type":"noauth"}])"), name);
    }
}

TEST_CASE("ToolsListResult: the descriptions tell ChatGPT when to call and when not to") {
    expect_contains(
        text_member(tool("review_answer"), "description"),
        "Only on explicit user request",
        "review_answer");
    expect_contains(
        text_member(tool("review_answer"), "description"),
        "do not start another review",
        "review_answer");
    expect_contains(
        text_member(tool("get_review"), "description"), "No new paid API calls", "get_review");
}

}  // namespace
