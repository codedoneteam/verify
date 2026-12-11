#include "models/review_input.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "models/context_message.hpp"
#include "models/invalid_input.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using mini_test::expect_throws;
using verify::models::ContextMessage;
using verify::models::InvalidInput;
using verify::models::ReviewInput;
using verify::models::Role;

constexpr const char* kTextLimitMessage =
    "question and answer must contain 1–200000 UTF-8 bytes each";

ContextMessage user(std::string content) {
    return {Role::User, std::move(content)};
}

ContextMessage assistant(std::string content) {
    return {Role::Assistant, std::move(content)};
}

ReviewInput make_input(
    std::string question = "Question",
    std::string answer = "Nine planets",
    std::vector<ContextMessage> context = {},
    std::string request_id = {}) {
    return ReviewInput(
        std::move(question), std::move(answer), std::move(context), true, std::move(request_id));
}

std::string repeat(std::string_view unit, std::size_t times) {
    std::string text;
    for (std::size_t i = 0; i < times; ++i) {
        text += unit;
    }
    return text;
}

std::vector<ContextMessage> messages(std::size_t count) {
    return std::vector<ContextMessage>(count, user("x"));
}

TEST_CASE("ReviewInput: keeps every field it was given") {
    const ReviewInput input("Q", "A", {user("earlier")}, false, "operation-1");

    expect_eq(input.question(), "Q", "question");
    expect_eq(input.answer(), "A", "answer");
    expect_eq(input.context().size(), 1U, "context size");
    expect_eq(input.context()[0].content, "earlier", "context content");
    expect(!input.context_complete(), "context_complete");
    expect_eq(input.request_id(), "operation-1", "request id");
}

TEST_CASE("ReviewInput: accepts a question and an answer of exactly 200000 bytes") {
    const ReviewInput input = make_input(std::string(200000, 'q'), std::string(200000, 'a'));

    expect_eq(input.question().size(), 200000U, "question size");
    expect_eq(input.answer().size(), 200000U, "answer size");
}

TEST_CASE("ReviewInput: rejects a question of 200001 bytes") {
    expect_throws<InvalidInput>(
        [] { static_cast<void>(make_input(std::string(200001, 'q'))); },
        kTextLimitMessage,
        "question");
}

TEST_CASE("ReviewInput: rejects an answer of 200001 bytes") {
    expect_throws<InvalidInput>(
        [] { static_cast<void>(make_input("Question", std::string(200001, 'a'))); },
        kTextLimitMessage,
        "answer");
}

TEST_CASE("ReviewInput: counts bytes, not characters, against the size limit") {
    const ReviewInput accepted = make_input(repeat("é", 100000));

    expect_eq(accepted.question().size(), 200000U, "100000 two-byte characters");
    expect_throws<InvalidInput>(
        [] { static_cast<void>(make_input(repeat("é", 100001))); },
        kTextLimitMessage,
        "100001 two-byte characters");
}

TEST_CASE("ReviewInput: rejects a blank question") {
    struct Case {
        const char* label;
        const char* text;
    };
    const Case cases[] = {{"empty", ""}, {"spaces", "   "}, {"mixed whitespace", "\t\r\n "}};

    for (const Case& test : cases) {
        expect_throws<InvalidInput>(
            [&] { static_cast<void>(make_input(test.text)); }, kTextLimitMessage, test.label);
    }
}

TEST_CASE("ReviewInput: rejects a blank answer") {
    struct Case {
        const char* label;
        const char* text;
    };
    const Case cases[] = {{"empty", ""}, {"spaces", "   "}, {"mixed whitespace", "\t\r\n "}};

    for (const Case& test : cases) {
        expect_throws<InvalidInput>(
            [&] { static_cast<void>(make_input("Question", test.text)); },
            kTextLimitMessage,
            test.label);
    }
}

TEST_CASE("ReviewInput: accepts 100 context messages and rejects 101") {
    const ReviewInput accepted = make_input("Q", "A", messages(100));

    expect_eq(accepted.context().size(), 100U, "100 messages");
    expect_throws<InvalidInput>(
        [] { static_cast<void>(make_input("Q", "A", messages(101))); },
        "Context or request_id too large",
        "101 messages");
}

TEST_CASE("ReviewInput: accepts a request id of 128 bytes and rejects 129") {
    const ReviewInput accepted = make_input("Q", "A", {}, std::string(128, 'r'));

    expect_eq(accepted.request_id().size(), 128U, "128 bytes");
    expect_throws<InvalidInput>(
        [] { static_cast<void>(make_input("Q", "A", {}, std::string(129, 'r'))); },
        "Context or request_id too large",
        "129 bytes");
}

TEST_CASE("ReviewInput: rejects a context message that is blank or over 200000 bytes") {
    struct Case {
        const char* label;
        std::string content;
    };
    const Case cases[] = {
        {"empty", ""},
        {"blank", " \n"},
        {"200001 bytes", std::string(200001, 'c')},
    };

    for (const Case& test : cases) {
        expect_throws<InvalidInput>(
            [&] { static_cast<void>(make_input("Q", "A", {user(test.content)})); },
            "Invalid context role or content",
            test.label);
    }
}

TEST_CASE("ReviewInput: accepts a context message of exactly 200000 bytes") {
    const ReviewInput input = make_input("Q", "A", {user(std::string(200000, 'c'))});

    expect_eq(input.context()[0].content.size(), 200000U, "message size");
}

TEST_CASE("ReviewInput: limits the context to 400000 bytes in total") {
    const ReviewInput accepted =
        make_input("Q", "A", {user(std::string(200000, 'x')), user(std::string(200000, 'y'))});

    expect_eq(accepted.context().size(), 2U, "400000 bytes");
    expect_throws<InvalidInput>(
        [] {
            static_cast<void>(make_input(
                "Q",
                "A",
                {user(std::string(200000, 'x')), user(std::string(200000, 'y')), user("z")}));
        },
        "Context exceeds 400000 UTF-8 bytes",
        "400001 bytes");
}

TEST_CASE("ReviewInput: rejects an assistant message that equals a short answer") {
    expect_throws<InvalidInput>(
        [] { static_cast<void>(make_input("Q", "Nine planets", {assistant("Nine planets")})); },
        "Exclude current answer from context",
        "equal to the answer");
}

TEST_CASE("ReviewInput: rejects an assistant message that contains an answer of 80 bytes") {
    const std::string answer(80, 'a');

    expect_throws<InvalidInput>(
        [&] {
            static_cast<void>(make_input("Q", answer, {assistant("before " + answer + " after")}));
        },
        "Exclude current answer from context",
        "answer of 80 bytes inside a message");
}

TEST_CASE("ReviewInput: lets an assistant message contain an answer shorter than 80 bytes") {
    const std::string answer(79, 'a');

    const ReviewInput input = make_input("Q", answer, {assistant("before " + answer + " after")});

    expect_eq(input.context().size(), 1U, "message kept");
}

TEST_CASE("ReviewInput: lets a user message repeat the answer") {
    const ReviewInput input = make_input("Q", "Nine planets", {user("Nine planets")});

    expect_eq(input.context().size(), 1U, "message kept");
}

TEST_CASE("same_content: ignores the request id") {
    const ReviewInput first = make_input("Q", "A", {user("x")}, "first");
    const ReviewInput second = make_input("Q", "A", {user("x")}, "second");

    expect(first.same_content(second), "only the request id differs");
}

TEST_CASE("same_content: tells apart inputs that differ in what is reviewed") {
    const ReviewInput base = make_input("Q", "A", {user("x")});
    const ReviewInput other_question = make_input("Other", "A", {user("x")});
    const ReviewInput other_answer = make_input("Q", "Other", {user("x")});
    const ReviewInput other_text = make_input("Q", "A", {user("y")});
    const ReviewInput other_role = make_input("Q", "A", {assistant("x")});
    const ReviewInput other_completeness("Q", "A", {user("x")}, false, "");

    expect(!base.same_content(other_question), "question");
    expect(!base.same_content(other_answer), "answer");
    expect(!base.same_content(other_text), "message text");
    expect(!base.same_content(other_role), "message role");
    expect(!base.same_content(other_completeness), "context_complete");
}

}  // namespace
