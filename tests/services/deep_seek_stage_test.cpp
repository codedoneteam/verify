#include "services/deep_seek_stage.hpp"

#include <chrono>
#include <string>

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
using verify::json::member;
using verify::json::Object;
using verify::json::text_member;
using verify::json::Value;
using verify::models::Provider;
using verify::models::Stage;
using verify::services::DeepSeekStage;
using verify::services::PostRequest;
using verify::test_support::body_of;
using verify::test_support::CerrCapture;
using verify::test_support::failure_of;
using verify::test_support::FakePost;
using verify::test_support::header_value;
using verify::test_support::make_config;
using verify::test_support::parse;
using verify::test_support::responses_input_of;
using verify::test_support::responses_reply;

TEST_CASE("DeepSeekStage: sends a streamed critique with the configured model and web search") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(responses_reply("Critique"));
    auto config = make_config();
    config.deepseek_model = "deepseek-v4-pro";
    config.stage_timeout = std::chrono::seconds(300);
    const Object input{{"question", "Question"}, {"answer", "Answer"}};

    expect_eq(DeepSeekStage(config, post.function()).run(input).critique, "Critique", "critique");

    const PostRequest request = post.requests().at(0);
    const Value body = body_of(request);
    expect_eq(request.url, "https://api.deepseek.com/responses", "url");
    expect(request.provider == Provider::DeepSeek, "provider");
    expect(request.stage == Stage::DeepSeek, "stage");
    expect_eq(request.timeout, std::chrono::seconds(300), "timeout");
    expect_eq(header_value(request, "Authorization"), "Bearer test-deepseek-key", "authorization");
    expect_eq(header_value(request, "Content-Type"), "application/json", "content type");
    expect_eq(responses_input_of(request), Value(input), "input document");
    expect_eq(text_member(body, "model"), "deepseek-v4-pro", "model");
    expect_eq(text_member(body, "instructions"), "DEEPSEEK PROMPT", "instructions");
    expect_eq(member(body, "stream"), Value(true), "stream");
    expect_eq(member(body, "max_output_tokens"), Value(128000), "output token limit");
    expect_eq(member(body, "reasoning"), parse(R"({"effort":"low"})"), "reasoning");
    expect_eq(member(body, "tools"), parse(R"([{"type":"web_search"}])"), "native search tool");
    expect(!body.as_object().contains("include"), "no unsupported search inclusion parameter");
    expect(!body.as_object().contains("service_tier"), "no OpenAI service tier");
}

TEST_CASE("DeepSeekStage: retains only native search sources and citations on the cited part") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(parse(
        R"({"status":"completed","output":[)"
        R"({"type":"web_search_call","status":"failed","action":{"type":"search","sources":[)"
        R"({"type":"url","url":"https://example.org/failed"}]}},)"
        R"({"type":"web_search_call","status":"completed","action":{"type":"search",)"
        R"("queries":["https://example.org/query"],"url":"https://example.org/action",)"
        R"("sources":[{"type":"url","url":"https://example.org/result","snippet":"A snippet"},)"
        R"({"type":"image","url":"https://example.org/image"}]}},)"
        R"({"type":"message","content":[{"type":"output_text","text":"Вывод.","annotations":[)"
        R"({"type":"url_citation","url":"https://example.org/cited","title":""},)"
        R"({"type":"url_citation","url":"https://example.org/cited"},)"
        R"({"type":"other","url":"https://example.org/other"},)"
        R"({"type":"url_citation","url":"ftp://example.org/file"}]},)"
        R"({"type":"output_text","text":"Uncited: https://example.org/prose"}]}]})"));
    const auto config = make_config();

    const auto result = DeepSeekStage(config, post.function()).run({});

    expect_eq(
        result.critique,
        "Вывод.\nNative source (passage unavailable): https://example.org/cited\n"
        "Uncited: https://example.org/prose",
        "one native citation follows its own block");
    expect_eq(result.sources.to_json().size(), 2U, "only supported provider metadata");
    expect(result.sources.contains("https://example.org/result"), "completed search hit");
    expect(result.sources.contains("https://example.org/cited"), "annotation without a title");
}

TEST_CASE("DeepSeekStage: preserves separate Unicode citation ranges for the same URL") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(parse(
        R"({"status":"completed","output":[{"type":"web_search_call","status":"completed",)"
        R"("action":{"type":"search"}},{"type":"message","content":[)"
        R"({"type":"output_text","text":"Ю🚀 A. Б B.","annotations":[)"
        R"({"type":"url_citation","url":"https://example.org/cited","start_index":0,"end_index":5},)"
        R"({"type":"url_citation","url":"https://example.org/cited","start_index":6,"end_index":10},)"
        R"({"type":"url_citation","url":"https://example.org/cited","start_index":0,"end_index":5},)"
        R"({"type":"url_citation","url":"https://example.org/other","start_index":0,"end_index":99})"
        R"(]}]}]})"));
    const auto config = make_config();

    const auto result = DeepSeekStage(config, post.function()).run({});

    expect_eq(
        result.critique,
        "Ю🚀 A. Б B.\n"
        "Native source for «Ю🚀 A.»: https://example.org/cited\n"
        "Native source for «Б B.»: https://example.org/cited\n"
        "Native source (passage unavailable): https://example.org/other\n",
        "exact passages with honest fallback for malformed offsets");
    expect_eq(result.sources.to_json().size(), 2U, "unique evidence URLs");
}

TEST_CASE("DeepSeekStage: logs DeepSeek search usage without the input or credentials") {
    const CerrCapture log;
    FakePost post;
    post.reply(parse(
        R"({"status":"completed","output":[{"type":"web_search_call","status":"completed","action":{"type":"search"}},)"
        R"({"type":"message","content":[{"type":"output_text","text":"Critique"}]}],)"
        R"("usage":{"input_tokens":120,"output_tokens":34,"server_tool_use":{"tool_search":2}}})"));
    const auto config = make_config();
    const Object input{{"question", "PRIVATE-INPUT"}};

    expect_eq(
        DeepSeekStage(config, post.function()).run(input).critique,
        "Critique",
        "skip tool output");

    const std::string text = log.text();
    expect_contains(text, "Verify stage=deepseek_critique elapsed_s=", "stage");
    expect_contains(text, " input_tokens=120 output_tokens=34 web_searches=2\n", "usage");
    expect(text.find("PRIVATE-INPUT") == std::string::npos, "input stays out of stderr");
    expect(text.find("test-deepseek-key") == std::string::npos, "key stays out of stderr");
}

TEST_CASE("DeepSeekStage: refuses a noncompleted response at the DeepSeek stage") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(parse(R"({"status":"incomplete"})"));
    const auto config = make_config();

    const auto failure =
        failure_of([&] { static_cast<void>(DeepSeekStage(config, post.function()).run({})); });

    expect(failure.stage == Stage::DeepSeek, "stage");
    expect_eq(failure.code, "INCOMPLETE_RESPONSE", "code");
}

}  // namespace
