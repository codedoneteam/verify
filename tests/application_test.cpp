#include "application.hpp"

#include <sstream>
#include <string>
#include <vector>

#include "support/cerr_capture.hpp"
#include "support/fake_post.hpp"
#include "support/json_builders.hpp"
#include "support/review_script.hpp"
#include "support/test.hpp"
#include "support/test_config.hpp"
#include "support/tool_results.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_contains;
using mini_test::expect_eq;
using verify::Application;
using verify::json::items;
using verify::json::member;
using verify::json::text_member;
using verify::json::Value;
using verify::test_support::CerrCapture;
using verify::test_support::FakePost;
using verify::test_support::make_config;
using verify::test_support::parse;
using verify::test_support::result_text;
using verify::test_support::kScriptedReview;
using verify::test_support::script_successful_review;
using verify::test_support::structured_content;

constexpr const char* kReviewCall =
    R"({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"review_answer","arguments":{"question":"Question","answer":"Nine planets","request_id":"operation-1"}}})";

/// Serves `input` and returns the lines the server wrote.
std::vector<Value> serve(Application& application, const std::string& input) {
    std::istringstream in(input);
    std::ostringstream out;
    application.run(in, out);
    std::vector<Value> replies;
    std::istringstream lines(out.str());
    for (std::string line; std::getline(lines, line);) {
        replies.push_back(parse(line));
    }
    return replies;
}

TEST_CASE("Application: run serves a whole MCP session over the streams") {
    const CerrCapture quiet;
    FakePost post;
    script_successful_review(post, "Eight planets.");
    Application application(make_config(), post.function());

    const std::vector<Value> replies = serve(
        application,
        std::string(
            R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25"}})") +
            "\n" + R"({"jsonrpc":"2.0","method":"notifications/initialized"})" + "\n" +
            R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})" + "\n" + kReviewCall + "\n" +
            kReviewCall + "\n");

    expect_eq(replies.size(), 4U, "one reply per request, none for the notification");
    expect_eq(
        text_member(member(replies[0], "result"), "protocolVersion"), "2025-11-25", "initialize");
    expect_eq(items(member(member(replies[1], "result"), "tools")).size(), 2U, "tools");
    expect_eq(result_text(member(replies[2], "result")), kScriptedReview, "review answer");
    expect_eq(
        text_member(structured_content(member(replies[3], "result")), "job_id"),
        text_member(structured_content(member(replies[2], "result")), "job_id"),
        "the repeated request id finds the same job");
    expect_eq(post.call_count(), 6U, "one paid review");
}

TEST_CASE("Application: run answers a malformed line with an error and keeps serving") {
    FakePost post;
    Application application(make_config(), post.function());

    const std::vector<Value> replies = serve(
        application,
        "{oops\n"
        R"({"jsonrpc":"2.0","id":2,"method":"ping"})"
        "\n");

    expect_eq(replies.size(), 2U, "replies");
    expect_eq(text_member(member(replies[0], "error"), "message"), "Parse error", "first reply");
    expect_eq(member(replies[1], "result"), parse("{}"), "second reply");
}

TEST_CASE("Application: run refuses a frame above 2 MiB and carries on with the next line") {
    FakePost post;
    Application application(make_config(), post.function());
    const std::string oversized(std::size_t{2} * 1024 * 1024 + 1, 'x');

    const std::vector<Value> replies =
        serve(application, oversized + "\n" + R"({"jsonrpc":"2.0","id":2,"method":"ping"})" + "\n");

    expect_eq(replies.size(), 2U, "replies");
    expect_eq(
        text_member(member(replies[0], "error"), "message"), "Frame too large", "first reply");
    expect_eq(member(replies[1], "result"), parse("{}"), "second reply");
}

TEST_CASE("Application: run keeps stdout for replies and sends diagnostics to stderr") {
    CerrCapture log;
    FakePost post;
    script_successful_review(post);
    Application application(make_config(), post.function());

    const std::vector<Value> replies = serve(application, std::string(kReviewCall) + "\n");

    expect_eq(replies.size(), 1U, "replies");
    expect_eq(text_member(replies[0], "jsonrpc"), "2.0", "the reply is JSON-RPC");
    expect_contains(log.text(), "Verify stage=gemini_critique", "Gemini diagnostics go to stderr");
    expect_contains(log.text(), "Verify stage=deepseek_critique", "diagnostics go to stderr");
}

TEST_CASE("Application: run returns when the input ends") {
    FakePost post;
    Application application(make_config(), post.function());

    const std::vector<Value> replies = serve(application, "");

    expect(replies.empty(), "nothing to answer");
}

}  // namespace
