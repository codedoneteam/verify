#include "dto/tool_call_request.hpp"

#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using verify::dto::ToolCallRequest;
using verify::test_support::parse;

TEST_CASE("ToolCallRequest: from_json reads the tool name and its arguments") {
    const ToolCallRequest call =
        ToolCallRequest::from_json(parse(R"({"name":"get_review","arguments":{"job_id":"abc"}})"));

    expect_eq(call.name, "get_review", "name");
    expect_eq(call.arguments, parse(R"({"job_id":"abc"})"), "arguments");
}

TEST_CASE("ToolCallRequest: from_json leaves the arguments null when there are none") {
    const ToolCallRequest call = ToolCallRequest::from_json(parse(R"({"name":"get_review"})"));

    expect(call.arguments.is_null(), "arguments are null");
}

TEST_CASE("ToolCallRequest: from_json leaves the name empty unless it is text") {
    struct Case {
        const char* label;
        const char* params;
    };
    const Case cases[] = {
        {"no name", "{}"},
        {"number", R"({"name":5})"},
        {"null", R"({"name":null})"},
        {"params not an object", "[]"},
        {"params null", "null"},
    };

    for (const Case& test : cases) {
        expect_eq(ToolCallRequest::from_json(parse(test.params)).name, "", test.label);
    }
}

}  // namespace
