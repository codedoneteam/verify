#include "services/gemini_stage.hpp"

#include <chrono>
#include <string>

#include "json/access.hpp"
#include "models/stage.hpp"
#include "support/cerr_capture.hpp"
#include "support/fake_post.hpp"
#include "support/json_builders.hpp"
#include "support/provider_replies.hpp"
#include "support/request_inspection.hpp"
#include "support/test.hpp"
#include "support/test_config.hpp"
#include "support/thrown.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_contains;
using mini_test::expect_eq;
using mini_test::require_eq;
using verify::json::items;
using verify::json::member;
using verify::json::Object;
using verify::json::text_member;
using verify::json::Value;
using verify::models::Provider;
using verify::models::Stage;
using verify::services::GeminiStage;
using verify::test_support::body_of;
using verify::test_support::CerrCapture;
using verify::test_support::external_search_reply;
using verify::test_support::failure_of;
using verify::test_support::FakePost;
using verify::test_support::gemini_reply;
using verify::test_support::header_value;
using verify::test_support::make_config;
using verify::test_support::parse;
using verify::test_support::upstream_error_of;

Value model_input(const Value& body) {
    const auto& content = items(member(body, "contents")).at(0);
    return parse(text_member(items(member(content, "parts")).at(0), "text"));
}

TEST_CASE("GeminiStage: plans a query and critiques the original input with external sources") {
    const CerrCapture quiet;
    auto config = make_config();
    config.stage_timeout = std::chrono::seconds(321);
    FakePost post;
    post.reply(gemini_reply("number of planets"))
        .reply(parse(
            R"({"results":[{"url":"https://example.org/gemini","title":"Fact",)"
            R"("content":"Explicit page text","summary":"SUMMARY","snippet":"SNIPPET"}]})"))
        .reply(gemini_reply("Eight planets. https://example.org/forged"));
    const Object original{{"question", "How many planets?"}, {"answer", "Nine."}};

    const auto result = GeminiStage(config, post.function()).run(original);

    expect_eq(result.critique, "Eight planets. https://example.org/forged", "visible critique");
    expect(result.sources.contains("https://example.org/gemini"), "exact external URL");
    expect(!result.sources.contains("https://example.org/forged"), "model text is not evidence");
    const auto requests = post.requests();
    require_eq(requests.size(), 3U, "planning, search and critique");
    const auto& planning = requests[0];
    const auto& search = requests[1];
    const auto& critique = requests[2];
    expect(planning.provider == Provider::Gemini, "planning provider");
    expect(search.provider == Provider::DeepSeek, "search provider");
    expect(critique.provider == Provider::Gemini, "critique provider");
    expect(search.stage == Stage::Gemini, "search belongs to the Gemini critique");
    expect_eq(
        planning.url,
        "https://generativelanguage.googleapis.com/v1beta/models/"
        "gemini-3.5-flash-lite:streamGenerateContent?alt=sse",
        "Gemini model and streaming endpoint");
    expect_eq(critique.url, planning.url, "same Gemini endpoint");
    expect_eq(header_value(planning, "x-goog-api-key"), "test-gemini-key", "Gemini key header");
    expect_eq(header_value(search, "Authorization"), "Bearer test-deepseek-key", "search key");
    expect_eq(search.url, "https://api.deepseek.com/v1/tools/search", "external search endpoint");
    expect_eq(search.timeout, std::chrono::seconds(321), "search timeout");
    expect_eq(
        body_of(search), parse(R"({"query":"number of planets","count":5,"need_content":true})"),
        "search asks for page content");

    const Value planning_body = body_of(planning);
    const Value critique_body = body_of(critique);
    expect(!planning_body.as_object().contains("tools"), "planning requires no built-in search");
    expect(!critique_body.as_object().contains("tools"), "critique uses external results");
    expect_eq(model_input(planning_body), Value(original), "original input for query planning");
    const Value grounded = model_input(critique_body);
    expect_eq(text_member(grounded, "question"), "How many planets?", "original question");
    expect_eq(text_member(grounded, "answer"), "Nine.", "original answer");
    const auto& sources = items(member(grounded, "web_search_results"));
    require_eq(sources.size(), 1U, "one source for the critique");
    expect_eq(text_member(sources[0], "url"), "https://example.org/gemini", "external source URL");
    const std::string source = boost::json::serialize(sources[0]);
    expect_contains(source, "Explicit page text", "external page content");
    expect(source.find("SUMMARY") == std::string::npos, "page content takes precedence over summary");
    expect(source.find("SNIPPET") == std::string::npos, "page content takes precedence over snippet");
}

TEST_CASE("GeminiStage: falls back to a summary when page content is blank") {
    const CerrCapture quiet;
    const auto config = make_config();
    FakePost post;
    post.reply(gemini_reply("facts"))
        .reply(parse(
            R"({"results":[{"url":"https://example.org/summary","title":"Source",)"
            R"("content":" \t","summary":"Useful summary","snippet":"Unused snippet"}]})"))
        .reply(gemini_reply("Critique"));

    const auto result = GeminiStage(config, post.function()).run({});

    const auto entries = result.sources.to_json();
    require_eq(entries.size(), 1U, "one usable source");
    const std::string source = boost::json::serialize(entries[0]);
    expect_contains(source, "Useful summary", "summary supports the critique");
    expect(source.find("Unused snippet") == std::string::npos, "summary takes precedence");
}

TEST_CASE("GeminiStage: accepts a query of 128 Unicode characters") {
    const CerrCapture quiet;
    const auto config = make_config();
    const std::string block = "🚀🚀🚀🚀🚀🚀🚀🚀";
    const auto repeat = block + block + block + block;
    const auto query = repeat + repeat + repeat + repeat;
    FakePost post;
    post.reply(gemini_reply(query)).reply(external_search_reply()).reply(gemini_reply("Critique"));

    const auto result = GeminiStage(config, post.function()).run({});

    expect_eq(result.critique, "Critique", "valid query continues to critique");
    expect_eq(text_member(body_of(post.requests().at(1)), "query"), query, "query is sent intact");
}

TEST_CASE("GeminiStage: rejects a query exceeding 128 Unicode characters before search") {
    const CerrCapture quiet;
    const auto config = make_config();
    FakePost post;
    post.reply(gemini_reply(std::string(128, 'x') + "🚀"));

    const auto failure = failure_of([&] {
        static_cast<void>(GeminiStage(config, post.function()).run({}));
    });

    expect(failure.stage == Stage::Gemini, "Gemini stage");
    expect_eq(failure.code, "INVALID_SEARCH_QUERY", "query limit");
    expect_eq(post.call_count(), 1U, "search was never called");
}

TEST_CASE("GeminiStage: stops before critique when search yields no usable sources") {
    const auto config = make_config();
    for (const auto* response : {
             R"({"results":[]})",
             R"({"results":{"url":"https://example.org/not-an-array"}})",
             R"({"results":[{"url":"javascript:bad","title":"Bad"}]})",
             R"({"results":[{"url":"https://example.org/empty","title":"URL with no evidence"}]})",
             R"({"results":[{"url":"https://example.org/blank","content":" ","summary":"\n","snippet":"\t"}]})",
         }) {
        const CerrCapture quiet;
        FakePost post;
        post.reply(gemini_reply("facts")).reply(parse(response));

        const auto failure = failure_of([&] {
            static_cast<void>(GeminiStage(config, post.function()).run({}));
        });

        expect(failure.stage == Stage::Gemini, "Gemini stage");
        expect_eq(failure.code, "SEARCH_NOT_PERFORMED", response);
        expect_eq(post.call_count(), 2U, "no critique or retry");
    }
}

TEST_CASE("GeminiStage: external search quota failure skips the critique") {
    const CerrCapture quiet;
    const auto config = make_config();
    FakePost post;
    post.reply(gemini_reply("facts")).fail("HTTP_429");

    const auto failure = upstream_error_of([&] {
        static_cast<void>(GeminiStage(config, post.function()).run({}));
    });

    expect_eq(failure.code, "HTTP_429", "quota failure");
    expect_eq(post.call_count(), 2U, "no critique or retry");
}

TEST_CASE("GeminiStage: refuses a critique past the response size limit") {
    const CerrCapture quiet;
    const auto config = make_config();
    FakePost post;
    post.reply(gemini_reply("facts"))
        .reply(external_search_reply())
        .reply(gemini_reply(std::string(16'777'217, 'x')));

    const auto failure = failure_of([&] {
        static_cast<void>(GeminiStage(config, post.function()).run({}));
    });

    expect(failure.stage == Stage::Gemini, "Gemini stage");
    expect_eq(failure.code, "RESPONSE_TOO_LARGE", "size limit");
}

}  // namespace
