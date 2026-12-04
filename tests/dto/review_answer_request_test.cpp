#include "dto/review_answer_request.hpp"

#include <string>

#include "models/invalid_input.hpp"
#include "models/role.hpp"
#include "support/json_builders.hpp"
#include "support/messages.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using mini_test::expect_throws;
using verify::dto::ReviewAnswerRequest;
using verify::json::Value;
using verify::models::InvalidInput;
using verify::models::Role;
using verify::test_support::parse;
using verify::test_support::valid_review_arguments;
using verify::test_support::with;

TEST_CASE("ReviewAnswerRequest: from_json reads a question and an answer and defaults the rest") {
    const ReviewAnswerRequest request = ReviewAnswerRequest::from_json(valid_review_arguments());

    expect_eq(request.question, "Question", "question");
    expect_eq(request.answer, "Nine planets", "answer");
    expect(request.context.empty(), "no context");
    expect(request.context_complete, "the context is complete unless said otherwise");
    expect_eq(request.request_id, "", "no request id");
}

TEST_CASE("ReviewAnswerRequest: from_json reads the context, the completeness and the request id") {
    const Value arguments = with(
        with(
            with(
                valid_review_arguments(),
                "context",
                parse(
                    R"([{"role":"user","content":"first"},{"role":"assistant","content":"second"}])")),
            "context_complete",
            false),
        "request_id",
        "operation-1");

    const ReviewAnswerRequest request = ReviewAnswerRequest::from_json(arguments);

    expect_eq(request.context.size(), 2U, "context size");
    expect_eq(request.context[0].role, "user", "first role");
    expect_eq(request.context[0].content, "first", "first content");
    expect_eq(request.context[1].role, "assistant", "second role");
    expect(!request.context_complete, "context_complete");
    expect_eq(request.request_id, "operation-1", "request id");
}

TEST_CASE("ReviewAnswerRequest: from_json rejects arguments that do not match the tool schema") {
    struct Case {
        const char* label;
        const char* arguments;
        const char* message;
    };
    const Case cases[] = {
        {"not an object", "[]", "question and answer must be strings"},
        {"null", "null", "question and answer must be strings"},
        {"no members", "{}", "question and answer must be strings"},
        {"question not text",
         R"({"question":5,"answer":"a"})",
         "question and answer must be strings"},
        {"answer missing", R"({"question":"q"})", "question and answer must be strings"},
        {"unknown member", R"({"question":"q","answer":"a","extra":1})", "Unknown review argument"},
        {"misspelled member",
         R"({"question":"q","answer":"a","requestId":"x"})",
         "Unknown review argument"},
        {"context not an array",
         R"({"question":"q","answer":"a","context":"x"})",
         "context must be an array"},
        {"context null",
         R"({"question":"q","answer":"a","context":null})",
         "context must be an array"},
        {"completeness not a boolean",
         R"({"question":"q","answer":"a","context_complete":1})",
         "context_complete must be boolean"},
        {"request id not text",
         R"({"question":"q","answer":"a","request_id":5})",
         "request_id must be a string"},
        {"context item not an object",
         R"({"question":"q","answer":"a","context":["x"]})",
         "Invalid context item"},
        {"context item empty",
         R"({"question":"q","answer":"a","context":[{}]})",
         "Invalid context item"},
        {"context item without content",
         R"({"question":"q","answer":"a","context":[{"role":"user"}]})",
         "Invalid context item"},
        {"context item with an extra member",
         R"({"question":"q","answer":"a","context":[{"role":"user","content":"x","extra":1}]})",
         "Invalid context item"},
        {"context item with other members",
         R"({"question":"q","answer":"a","context":[{"role":"user","text":"x"}]})",
         "Invalid context item"},
        {"context role not text",
         R"({"question":"q","answer":"a","context":[{"role":1,"content":"x"}]})",
         "Invalid context item"},
        {"context content not text",
         R"({"question":"q","answer":"a","context":[{"role":"user","content":1}]})",
         "Invalid context item"},
    };

    for (const Case& test : cases) {
        expect_throws<InvalidInput>(
            [&] { static_cast<void>(ReviewAnswerRequest::from_json(parse(test.arguments))); },
            test.message,
            test.label);
    }
}

TEST_CASE("ReviewAnswerRequest: from_json reports an unknown member before a wrongly typed one") {
    expect_throws<InvalidInput>(
        [] {
            static_cast<void>(ReviewAnswerRequest::from_json(
                parse(R"({"question":"q","answer":"a","extra":1,"context":"x"})")));
        },
        "Unknown review argument",
        "unknown member and bad context");
}

TEST_CASE("ReviewAnswerRequest: to_input turns the wire roles into the roles of the model") {
    const ReviewAnswerRequest request = ReviewAnswerRequest::from_json(with(
        valid_review_arguments(),
        "context",
        parse(R"([{"role":"user","content":"first"},{"role":"assistant","content":"second"}])")));

    const auto input = request.to_input();

    expect_eq(input.context().size(), 2U, "context size");
    expect(input.context()[0].role == Role::User, "first role");
    expect(input.context()[1].role == Role::Assistant, "second role");
    expect_eq(input.question(), "Question", "question");
    expect_eq(input.answer(), "Nine planets", "answer");
}

TEST_CASE("ReviewAnswerRequest: to_input rejects a role the model does not know") {
    const char* const roles[] = {"system", "tool", "", "User"};

    for (const char* role : roles) {
        const ReviewAnswerRequest request = ReviewAnswerRequest::from_json(with(
            valid_review_arguments(),
            "context",
            parse(std::string(R"([{"role":")") + role + R"(","content":"x"}])")));

        expect_throws<InvalidInput>(
            [&] { static_cast<void>(request.to_input()); },
            "Invalid context role or content",
            std::string("role '") + role + "'");
    }
}

TEST_CASE("ReviewAnswerRequest: to_input hands the size limits of the model through") {
    const ReviewAnswerRequest request =
        ReviewAnswerRequest::from_json(with(valid_review_arguments(), "question", "  "));

    expect_throws<InvalidInput>(
        [&] { static_cast<void>(request.to_input()); },
        "question and answer must contain 1–200000 UTF-8 bytes each",
        "blank question");
}

}  // namespace
