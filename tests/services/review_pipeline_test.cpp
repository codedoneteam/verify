#include "services/review_pipeline.hpp"

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <string>
#include <vector>

#include "models/context_message.hpp"
#include "services/upstream_error.hpp"
#include "support/cerr_capture.hpp"
#include "support/fake_post.hpp"
#include "support/gate.hpp"
#include "support/json_builders.hpp"
#include "support/provider_replies.hpp"
#include "support/request_inspection.hpp"
#include "support/review_script.hpp"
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
using verify::json::text_member;
using verify::json::Value;
using verify::models::ContextMessage;
using verify::models::ReviewInput;
using verify::models::Role;
using verify::models::Stage;
using verify::services::PostRequest;
using verify::services::ReviewPipeline;
using verify::services::UpstreamError;
using verify::test_support::body_of;
using verify::test_support::CerrCapture;
using verify::test_support::external_search_reply;
using verify::test_support::fable_input_of;
using verify::test_support::fable_reply;
using verify::test_support::failure_of;
using verify::test_support::FakePost;
using verify::test_support::Gate;
using verify::test_support::gemini_reply;
using verify::test_support::make_config;
using verify::test_support::parse;
using verify::test_support::responses_input_of;
using verify::test_support::responses_reply;
using verify::test_support::script_successful_review;

ReviewInput default_input() {
    return ReviewInput(
        "Question",
        "Nine planets",
        {ContextMessage{Role::User, "Previous scope"},
         ContextMessage{Role::Assistant, "Earlier reply"}},
        false,
        "operation-1");
}

std::string review(FakePost& post, ReviewPipeline::StageObserver observe = [](Stage) {}) {
    const ReviewPipeline pipeline(make_config(), post.function(), [] {
        return std::chrono::system_clock::time_point(std::chrono::seconds(1796293230));
    });
    return pipeline.review(default_input(), observe);
}

const PostRequest& request_at(const std::vector<PostRequest>& calls, Stage stage) {
    const auto found = std::ranges::find(calls, stage, &PostRequest::stage);
    mini_test::require(found != calls.end(), "the provider stage was called");
    return *found;
}

Value gemini_input_of(const PostRequest& request) {
    const Value body = body_of(request);
    const auto& content = items(member(body, "contents")).at(0);
    return parse(text_member(items(member(content, "parts")).at(0), "text"));
}

TEST_CASE("ReviewPipeline: three critics run concurrently on the same input before synthesis") {
    const CerrCapture quiet;
    Gate deepseek_arrived;
    Gate gemini_arrived;
    Gate claude_arrived;
    FakePost post;
    post.respond_with(Stage::DeepSeek, [&deepseek_arrived, &gemini_arrived, &claude_arrived](const PostRequest&) {
        deepseek_arrived.open();
        gemini_arrived.wait();
        claude_arrived.wait();
        return responses_reply("Shared concern.\nDeepSeek position.");
    });
    post.respond_with(Stage::Gemini, [&gemini_arrived, &deepseek_arrived](const PostRequest&) {
        gemini_arrived.open();
        deepseek_arrived.wait();
        return gemini_reply("facts");
    });
    post.respond_with(Stage::Critique, [&](const PostRequest&) {
        claude_arrived.open();
        deepseek_arrived.wait();
        return fable_reply("Claude position.");
    });
    post.reply(Stage::Gemini, external_search_reply())
        .reply(Stage::Gemini, gemini_reply("Shared concern.\nGemini position."))
        .reply(Stage::Luna, responses_reply("Answer from Astra."));

    expect_eq(
        review(post),
        "## Критика DeepSeek\n\nShared concern.\nDeepSeek position.\n\n"
        "## Критика Gemini\n\nShared concern.\nGemini position.\n\n"
        "## Критика Claude\n\nClaude position.\nNative source: https://example.org/facts\n\n\n"
        "## Итоговый ответ Astra\n\nAnswer from Astra.",
        "original critiques in fixed order, followed by the Astra answer");
    const auto calls = post.requests();
    require_eq(calls.size(), 6U, "three critiques followed by synthesis");
    const auto& deepseek = request_at(calls, Stage::DeepSeek);
    const auto& gemini = request_at(calls, Stage::Gemini);
    const auto& claude = request_at(calls, Stage::Critique);
    const Value claude_body = body_of(claude);
    expect_eq(text_member(claude_body, "model"), "claude-fable-5-2", "Claude model");
    expect_eq(text_member(member(claude_body, "output_config"), "effort"), "low", "Claude effort");
    expect_eq(
        text_member(items(member(claude_body, "tools")).at(0), "name"),
        "web_search",
        "Claude native search");
    const Value expected = parse(
        R"({"question":"Question","context":[{"role":"user","content":"Previous scope"},)"
        R"({"role":"assistant","content":"Earlier reply"}],"context_complete":false,)"
        R"("as_of":"2026-12-03T10:20:30Z","answer":"Nine planets"})");
    expect_eq(responses_input_of(deepseek), expected, "DeepSeek input");
    expect_eq(gemini_input_of(gemini), expected, "Gemini input");
    expect_eq(fable_input_of(claude), expected, "Claude input");
    expect_eq(
        text_member(member(body_of(deepseek), "reasoning"), "effort"), "low", "DeepSeek effort");
    expect_eq(
        member(body_of(deepseek), "tools"),
        parse(R"([{"type":"web_search"}])"),
        "DeepSeek web search");

    const PostRequest& luna = calls[5];
    expect(luna.stage == Stage::Luna, "synthesis runs last");
    expect_eq(text_member(body_of(luna), "model"), "gpt-6.2-astra", "synthesis model");
    expect_eq(text_member(body_of(luna), "instructions"), "LUNA PROMPT", "synthesis prompt");
    expect_eq(member(body_of(luna), "tools"), parse(R"([{"type":"web_search"}])"), "Astra search");
    expect_eq(text_member(body_of(luna), "service_tier"), "default", "synthesis tier");
    const Value input = responses_input_of(luna);
    expect_eq(
        text_member(input, "deepseek_critique"),
        "Shared concern.\nDeepSeek position.",
        "DeepSeek's complete critique under its own name");
    expect_eq(
        text_member(input, "gemini_critique"),
        "Shared concern.\nGemini position.",
        "Gemini critique under its own name");
    expect_eq(items(member(input, "gemini_sources")).size(), 1U, "external result reaches Astra");
    expect_eq(text_member(input, "answer"), "Nine planets", "original answer");
    expect_eq(
        text_member(input, "claude_critique"),
        "Claude position.\nNative source: https://example.org/facts\n",
        "Claude critique");
    expect_eq(items(member(input, "claude_sources")).size(), 1U, "Claude source");
    expect_eq(text_member(input, "question"), "Question", "original question");
    expect_eq(member(input, "deepseek_sources"), parse("[]"), "DeepSeek found no sources");
    for (const auto& call : calls) {
        expect(call.body.find("operation-1") == std::string::npos, "no request ID sent upstream");
    }
}

TEST_CASE("ReviewPipeline: gives Astra each critic's evidence and accepts all exact URLs") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(Stage::DeepSeek, parse(
        R"({"status":"completed","output":[{"type":"web_search_call","status":"completed","action":{"type":"search"}},)"
        R"({"type":"message","content":[)"
        R"({"type":"output_text","text":"DeepSeek claim.","annotations":[)"
        R"({"type":"url_citation","url":"https://example.org/deepseek?key=1","start_index":0,"end_index":15}]}]}]})"));
    post.reply(Stage::Gemini, gemini_reply("facts"))
        .reply(Stage::Gemini, external_search_reply())
        .reply(Stage::Gemini, gemini_reply("Gemini claim."))
        .reply(Stage::Critique, fable_reply("Claude claim."));
    constexpr auto kAnswer =
        "DeepSeek cites https://example.org/deepseek?key=1. "
        "Gemini cites https://example.org/gemini. Astra cites https://example.org/astra.";
    post.reply(Stage::Luna, parse(
        R"({"status":"completed","output":[{"type":"web_search_call","status":"completed","action":{"type":"search"}},)"
        R"({"type":"message","content":[{"type":"output_text","text":")" +
        std::string(kAnswer) +
        R"(","annotations":[{"type":"url_citation","url":"https://example.org/astra",)"
        R"("start_index":108,"end_index":133}]}]}]})"));

    expect_eq(
        review(post),
        std::string(
            "## Критика DeepSeek\n\nDeepSeek claim.\n\n"
            "## Критика Gemini\n\nGemini claim.\n\n"
            "## Критика Claude\n\nClaude claim.\nNative source: https://example.org/facts\n\n\n"
            "## Итоговый ответ Astra\n\n") + kAnswer,
        "display uses raw critiques and preserves Astra links from all registries");

    const Value synthesis = responses_input_of(post.requests().at(5));
    const auto& deepseek = items(member(synthesis, "deepseek_sources"));
    const auto& gemini = items(member(synthesis, "gemini_sources"));
    require_eq(gemini.size(), 1U, "only Gemini evidence");
    expect_eq(text_member(gemini.at(0), "url"), "https://example.org/gemini", "Gemini URL");
    expect_contains(boost::json::serialize(gemini.at(0)), "External finding", "external snippet");
    require_eq(deepseek.size(), 1U, "only DeepSeek evidence");
    expect_eq(
        text_member(deepseek.at(0), "url"), "https://example.org/deepseek?key=1", "DeepSeek URL");
    expect_contains(
        text_member(synthesis, "deepseek_critique"),
        "DeepSeek claim.\nNative source for «DeepSeek claim.»:",
        "DeepSeek basis");
}

TEST_CASE("ReviewPipeline: reports the critique group, synthesis, and validation") {
    const CerrCapture quiet;
    FakePost post;
    script_successful_review(post);
    std::vector<Stage> stages;

    static_cast<void>(review(post, [&stages](Stage stage) { stages.push_back(stage); }));

    require_eq(stages.size(), 3U, "stages");
    expect(stages[0] == Stage::Critique, "critiques");
    expect(stages[1] == Stage::Luna, "synthesis");
    expect(stages[2] == Stage::Validation, "validation");
}

TEST_CASE("ReviewPipeline: retries each stage once after an unauthorized response") {
    for (Stage stage : {Stage::Critique, Stage::DeepSeek, Stage::Gemini, Stage::Luna}) {
        const CerrCapture quiet;
        FakePost post;
        post.fail(stage, "HTTP_401");
        script_successful_review(post);

        expect_eq(review(post), verify::test_support::kScriptedReview, "recovered review");
        const auto calls = post.requests();
        expect_eq(std::ranges::count(calls, Stage::DeepSeek, &PostRequest::stage),
                  stage == Stage::DeepSeek ? 2 : 1, "DeepSeek requests");
        expect_eq(std::ranges::count(calls, Stage::Gemini, &PostRequest::stage),
                  stage == Stage::Gemini ? 4 : 3, "Gemini requests");
        expect_eq(std::ranges::count(calls, Stage::Critique, &PostRequest::stage),
                  stage == Stage::Critique ? 2 : 1, "Claude requests");
        expect_eq(std::ranges::count(calls, Stage::Luna, &PostRequest::stage),
                  stage == Stage::Luna ? 2 : 1, "Astra requests");
    }
}

TEST_CASE("ReviewPipeline: omits each critic after two failed attempts") {
    struct Case {
        Stage stage;
        const char* heading;
        const char* critique_key;
        const char* sources_key;
    };
    const Case cases[] = {
        {Stage::DeepSeek, "## Критика DeepSeek", "deepseek_critique", "deepseek_sources"},
        {Stage::Gemini, "## Критика Gemini", "gemini_critique", "gemini_sources"},
        {Stage::Critique, "## Критика Claude", "claude_critique", "claude_sources"},
    };
    for (const Case& test : cases) {
        const CerrCapture quiet;
        FakePost post;
        post.fail(test.stage, "TIMEOUT").fail(test.stage, "HTTP_429");
        script_successful_review(post);

        const std::string answer = review(post);

        expect(answer.find(test.heading) == std::string::npos, test.heading);
        expect_contains(answer, "## Итоговый ответ Astra", "synthesis still runs");
        const auto calls = post.requests();
        expect_eq(std::ranges::count(calls, test.stage, &PostRequest::stage), 2, test.heading);
        const auto input = responses_input_of(request_at(calls, Stage::Luna)).as_object();
        expect(!input.contains(test.critique_key), test.critique_key);
        expect(!input.contains(test.sources_key), test.sources_key);
    }
}

TEST_CASE("ReviewPipeline: fails without calling Astra when all critics fail twice") {
    const CerrCapture quiet;
    FakePost post;
    for (Stage stage : {Stage::DeepSeek, Stage::Gemini, Stage::Critique}) {
        post.fail(stage, "TIMEOUT").fail(stage, "HTTP_429");
    }

    const auto failure = failure_of([&post] { static_cast<void>(review(post)); });

    expect(failure.stage == Stage::Critique, "critique group stage");
    expect_eq(failure.code, "ALL_CRITIQUES_FAILED", "failure code");
    expect_eq(post.call_count(), 6U, "two requests per critic");
    expect_eq(
        std::ranges::count(post.requests(), Stage::Luna, &PostRequest::stage), 0, "no synthesis");
}

TEST_CASE("ReviewPipeline: drops evidence from Claude's failed first attempt") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(Stage::Critique, parse(
        R"({"stop_reason":"refusal","content":[{"type":"web_search_tool_result","tool_use_id":"first",)"
        R"("content":[{"type":"web_search_result","url":"https://example.org/failed"}]}]})"));
    script_successful_review(post);

    expect_eq(review(post), verify::test_support::kScriptedReview, "retry succeeds");

    const auto calls = post.requests();
    const Value input = responses_input_of(request_at(calls, Stage::Luna));
    const auto& sources = items(member(input, "claude_sources"));
    require_eq(sources.size(), 1U, "only the successful attempt's source survives");
    expect_eq(text_member(sources.at(0), "url"), verify::test_support::kFactsUrl, "successful URL");
}

TEST_CASE("ReviewPipeline: restarts Gemini from query generation after external search fails") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(Stage::Gemini, gemini_reply("first query")).fail(Stage::Gemini, "HTTP_401");
    script_successful_review(post);

    expect_eq(review(post), verify::test_support::kScriptedReview, "recovered review");
    std::vector<PostRequest> gemini_calls;
    for (const auto& call : post.requests()) {
        if (call.stage == Stage::Gemini) {
            gemini_calls.push_back(call);
        }
    }
    require_eq(gemini_calls.size(), 5U, "first plan and search, then full second attempt");
    expect_eq(gemini_calls[0].url, gemini_calls[2].url, "retry begins with Gemini planning");
    expect_eq(text_member(body_of(gemini_calls[1]), "query"), "first query", "failed search");
    expect_eq(text_member(body_of(gemini_calls[3]), "query"), "facts", "search uses the new plan");
    expect_eq(gemini_calls[4].url, gemini_calls[0].url, "final critique uses Gemini");
    expect_eq(post.call_count(), 8U, "each other model requested once");
}

TEST_CASE("ReviewPipeline: does not use DeepSeek or Astra responses that omitted search") {
    const CerrCapture quiet;
    FakePost post;
    const Value no_search = parse(
        R"({"status":"completed","output":[{"type":"message",)"
        R"("content":[{"type":"output_text","text":"No search"}]}]})");
    post.reply(Stage::DeepSeek, no_search).reply(Stage::DeepSeek, no_search);
    post.reply(Stage::Luna, no_search).reply(Stage::Luna, no_search);
    script_successful_review(post);

    const std::string answer = review(post);

    expect(answer.find("## Критика DeepSeek") == std::string::npos, "DeepSeek omitted");
    expect(answer.find("## Итоговый ответ Astra") == std::string::npos, "synthesis omitted");
    expect_contains(answer, "## Критика Gemini", "Gemini preserved");
    expect_contains(answer, "## Критика Claude", "Claude preserved");
    expect_eq(post.call_count(), 8U, "DeepSeek and Astra retried once each");
}

TEST_CASE("ReviewPipeline: discards Claude answers that omit search on both attempts") {
    const CerrCapture quiet;
    FakePost post;
    const auto no_search = parse(
        R"({"stop_reason":"end_turn","content":[{"type":"text","text":"No search"}]})");
    post.reply(Stage::Critique, no_search).reply(Stage::Critique, no_search);
    script_successful_review(post);

    const std::string answer = review(post);

    expect(answer.find("## Критика Claude") == std::string::npos, "Claude omitted");
    expect_contains(answer, "## Итоговый ответ Astra", "synthesis still runs");
    expect_eq(std::ranges::count(post.requests(), Stage::Critique, &PostRequest::stage), 2,
              "Claude retried once");
}

TEST_CASE("ReviewPipeline: preserves unregistered URLs in all displayed sections") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(Stage::DeepSeek, responses_reply("Claim https://example.org/unknown-deepseek"))
        .reply(Stage::Gemini, gemini_reply("facts"))
        .reply(Stage::Gemini, external_search_reply())
        .reply(Stage::Gemini, gemini_reply("Claim https://example.org/unknown-gemini"))
        .reply(Stage::Critique, fable_reply("Claude critique"))
        .reply(Stage::Luna, responses_reply("[answer](https://example.org/unknown-astra)"));

    expect_eq(
        review(post),
        "## Критика DeepSeek\n\nClaim https://example.org/unknown-deepseek\n\n"
        "## Критика Gemini\n\nClaim https://example.org/unknown-gemini\n\n"
        "## Критика Claude\n\nClaude critique\nNative source: https://example.org/facts\n\n\n"
        "## Итоговый ответ Astra\n\n[answer](https://example.org/unknown-astra)",
        "links are returned verbatim");
    expect_eq(post.call_count(), 6U, "links do not cause retries");
}

TEST_CASE("ReviewPipeline: unexpected provider errors do not expose internal details") {
    const CerrCapture log;
    FakePost post;
    const auto respond = [](const PostRequest&) -> Value {
        throw std::runtime_error("secret internal detail");
    };
    post.respond_with(Stage::DeepSeek, respond).respond_with(Stage::DeepSeek, respond);
    script_successful_review(post);

    expect_contains(review(post), "## Итоговый ответ Astra", "remaining critics reach synthesis");
    expect(log.text().find("secret internal detail") == std::string::npos, "no secret in log");
}

TEST_CASE("ReviewPipeline: returns the original critiques when Astra fails twice") {
    struct NonstandardFailure {};
    const CerrCapture quiet;
    FakePost post;
    const auto respond = [](const PostRequest&) -> Value {
        throw NonstandardFailure{};
    };
    post.respond_with(Stage::Luna, respond).respond_with(Stage::Luna, respond);
    script_successful_review(post);

    expect_eq(
        review(post),
        "## Критика DeepSeek\n\nDeepSeek critique\n\n"
        "## Критика Gemini\n\nGemini critique\n\n"
        "## Критика Claude\n\nClaude critique\nNative source: https://example.org/facts\n",
        "all available critiques without an empty synthesis heading");
    expect_eq(post.call_count(), 7U, "Astra was attempted twice, each critic ran once");
}

TEST_CASE("ReviewPipeline: redacted provider failures retain their diagnostic details") {
    const CerrCapture log;
    FakePost post;
    const auto respond = [](const PostRequest&) -> Value {
        throw UpstreamError("STREAM_ERROR", "Provider stream reported failure: overloaded_error");
    };
    post.respond_with(Stage::Gemini, respond).respond_with(Stage::Gemini, respond);
    script_successful_review(post);

    expect_contains(review(post), "## Итоговый ответ Astra", "remaining critics reach synthesis");
    expect_contains(
        log.text(),
        " detail=\"Provider stream reported failure: overloaded_error\"\n",
        "provider diagnostic");
}

}  // namespace
