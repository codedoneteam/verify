#include "services/review_pipeline.hpp"

#include <chrono>
#include <stdexcept>
#include <string>
#include <vector>

#include "models/context_message.hpp"
#include "models/review_input.hpp"
#include "models/stage.hpp"
#include "support/cerr_capture.hpp"
#include "support/fake_post.hpp"
#include "support/json_builders.hpp"
#include "support/manual_clock.hpp"
#include "support/provider_replies.hpp"
#include "support/request_inspection.hpp"
#include "support/test.hpp"
#include "support/test_config.hpp"
#include "support/thrown.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_contains;
using mini_test::expect_eq;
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
using verify::test_support::astra_input_of;
using verify::test_support::astra_reply;
using verify::test_support::body_of;
using verify::test_support::CerrCapture;
using verify::test_support::document_citation_block;
using verify::test_support::fable_input_of;
using verify::test_support::fable_reply;
using verify::test_support::fable_reply_without_hits;
using verify::test_support::failure_of;
using verify::test_support::FakePost;
using verify::test_support::fetch_result_block;
using verify::test_support::make_config;
using verify::test_support::ManualClock;
using verify::test_support::parse;
using verify::test_support::with_block;

/// 2026-12-03T10:20:30Z, far from the real "now".
const std::chrono::system_clock::time_point kFixedTime{std::chrono::seconds(1796293230)};

ReviewInput default_input() {
    return ReviewInput(
        "Question",
        "Nine planets",
        {ContextMessage{Role::User, "Previous scope"},
         ContextMessage{Role::Assistant, "Earlier reply"}},
        false,
        "operation-1");
}

/// Runs a whole review on `post` and returns the answer.
std::string review(FakePost& post, const ReviewInput& input, std::vector<Stage>* stages = nullptr) {
    const ManualClock<std::chrono::system_clock> clock(kFixedTime);
    const ReviewPipeline pipeline(make_config(), post.function(), clock.as_function());
    return pipeline.review(input, [stages](Stage stage) {
        if (stages != nullptr) {
            stages->push_back(stage);
        }
    });
}

void script_reviews(FakePost& post, std::string_view answer = "Eight planets.") {
    post.reply(fable_reply("research report", "s-research"))
        .reply(fable_reply("critique report", "s-critique"))
        .reply(astra_reply(answer));
}

TEST_CASE("ReviewPipeline: review runs the research, the critique and the arbitration in order") {
    const CerrCapture quiet;
    FakePost post;
    script_reviews(post, "Eight planets.");

    const std::string answer = review(post, default_input());

    expect_eq(answer, "Eight planets.", "answer");
    const auto requests = post.requests();
    expect_eq(requests.size(), 3U, "requests");
    expect_eq(text_member(body_of(requests[0]), "system"), "RESEARCH PROMPT", "research prompt");
    expect_eq(text_member(body_of(requests[1]), "system"), "CRITIQUE PROMPT", "critique prompt");
    expect_eq(text_member(body_of(requests[2]), "instructions"), "ASTRA PROMPT", "astra prompt");
    expect_eq(
        requests[2].url, "https://api.openai.com/v1/responses", "the arbitration goes to OpenAI");
}

TEST_CASE("ReviewPipeline: review keeps the first pass blind to the answer") {
    const CerrCapture quiet;
    FakePost post;
    script_reviews(post);

    static_cast<void>(review(post, default_input()));

    expect_eq(
        fable_input_of(post.requests().at(0)),
        parse(
            R"({"question":"Question","context":[{"role":"user","content":"Previous scope"},)"
            R"({"role":"assistant","content":"Earlier reply"}],"context_complete":false,)"
            R"("as_of":"2026-12-03T10:20:30Z"})"),
        "research input");
}

TEST_CASE(
    "ReviewPipeline: review hands the critique the answer, the research and the sources so far") {
    const CerrCapture quiet;
    FakePost post;
    script_reviews(post);

    static_cast<void>(review(post, default_input()));

    const Value input = fable_input_of(post.requests().at(1));
    expect_eq(text_member(input, "question"), "Question", "question");
    expect_eq(text_member(input, "answer"), "Nine planets", "answer");
    expect_eq(text_member(input, "independent_report"), "research report\n", "research report");
    expect_eq(text_member(input, "as_of"), "2026-12-03T10:20:30Z", "as_of");
    expect_eq(items(member(input, "evidence")).size(), 1U, "sources of the research");
    expect_eq(
        text_member(items(member(input, "evidence")).at(0), "url"),
        "https://example.org/facts",
        "source");
    expect_eq(
        items(member(body_of(post.requests().at(1)), "messages")).size(),
        1U,
        "a conversation of its own");
}

TEST_CASE("ReviewPipeline: review hands Astra everything the earlier stages produced") {
    const CerrCapture quiet;
    FakePost post;
    script_reviews(post);

    static_cast<void>(review(post, default_input()));

    const Value input = astra_input_of(post.requests().at(2));
    expect_eq(text_member(input, "question"), "Question", "question");
    expect_eq(text_member(input, "answer"), "Nine planets", "answer");
    expect_eq(text_member(input, "independent_report"), "research report\n", "research report");
    expect_eq(text_member(input, "critique"), "critique report\n", "critique");
    expect_eq(member(input, "context_complete"), Value(false), "context_complete");
    expect_eq(items(member(input, "context")).size(), 2U, "context");
}

TEST_CASE("ReviewPipeline: review does not forward the request id to any model") {
    const CerrCapture quiet;
    FakePost post;
    script_reviews(post);

    static_cast<void>(review(post, default_input()));

    for (const PostRequest& request : post.requests()) {
        expect(
            request.body.find("operation-1") == std::string::npos,
            "request id absent from the body");
    }
}

TEST_CASE("ReviewPipeline: review lists a source seen in both stages once") {
    const CerrCapture quiet;
    FakePost post;
    script_reviews(post);

    static_cast<void>(review(post, default_input()));

    const Value evidence = member(astra_input_of(post.requests().at(2)), "evidence");
    expect_eq(items(evidence).size(), 1U, "sources");
    expect_eq(items(member(items(evidence).at(0), "excerpts")).size(), 1U, "same excerpt once");
}

TEST_CASE("ReviewPipeline: review passes the sources of the critique on to Astra") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply("research report", "s1"))
        .reply(parse(
            R"({"stop_reason":"end_turn","usage":{"server_tool_use":{"web_search_requests":1}},"content":[
                {"type":"web_search_tool_result","tool_use_id":"c1","content":[
                    {"type":"web_search_result","url":"https://example.org/second","title":"Second"}]},
                {"type":"text","text":"critique report"}]})"))
        .reply(astra_reply("Eight planets. [Second](https://example.org/second)"));

    const std::string answer = review(post, default_input());

    expect_eq(
        items(member(fable_input_of(post.requests().at(1)), "evidence")).size(),
        1U,
        "critique sees the research sources");
    expect_eq(
        items(member(astra_input_of(post.requests().at(2)), "evidence")).size(),
        2U,
        "Astra sees both");
    expect_contains(answer, "https://example.org/second", "the answer may link the new source");
}

TEST_CASE("ReviewPipeline: review tells the observer about each stage as it starts") {
    const CerrCapture quiet;
    FakePost post;
    script_reviews(post);
    std::vector<Stage> stages;

    static_cast<void>(review(post, default_input(), &stages));

    expect_eq(stages.size(), 4U, "stages");
    expect(stages[0] == Stage::Research, "first");
    expect(stages[1] == Stage::Critique, "second");
    expect(stages[2] == Stage::Astra, "third");
    expect(stages[3] == Stage::Validation, "fourth");
}

TEST_CASE(
    "ReviewPipeline: review fails in the research when no search succeeded, and stops there") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(parse(
        R"({"stop_reason":"end_turn","content":[{"type":"text","text":"claims a search"}]})"));
    std::vector<Stage> stages;

    const auto failure =
        failure_of([&] { static_cast<void>(review(post, default_input(), &stages)); });

    expect_eq(failure.code, "WEB_SEARCH_REQUIRED", "code");
    expect(failure.stage == Stage::Research, "stage");
    expect_eq(post.call_count(), 1U, "requests: no next stage");
    expect_eq(stages.size(), 1U, "stages entered");
}

TEST_CASE(
    "ReviewPipeline: review fails in the critique when its search fails, without asking Astra") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply("research report"))
        .reply(parse(
            R"({"stop_reason":"end_turn","content":[{"type":"web_search_tool_result","tool_use_id":"s","content":{"type":"web_search_tool_result_error","error_code":"unavailable"}}]})"));

    const auto failure = failure_of([&] { static_cast<void>(review(post, default_input())); });

    expect_eq(failure.code, "WEB_SEARCH_FAILED", "code");
    expect(failure.stage == Stage::Critique, "stage");
    expect_eq(post.call_count(), 2U, "requests");
}

TEST_CASE("ReviewPipeline: review fails when Astra declines to answer") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply("research"))
        .reply(fable_reply("critique"))
        .reply(parse(
            R"({"status":"completed","output":[{"type":"message","content":[{"type":"refusal","refusal":"no"}]}]})"));

    const auto failure = failure_of([&] { static_cast<void>(review(post, default_input())); });

    expect_eq(failure.code, "MODEL_REFUSAL", "code");
    expect(failure.stage == Stage::Astra, "stage");
}

TEST_CASE(
    "ReviewPipeline: review refuses an answer that links a source nobody saw, without retrying") {
    const CerrCapture quiet;
    FakePost post;
    script_reviews(post, "[fake](https://evil.example/)");

    const auto failure = failure_of([&] { static_cast<void>(review(post, default_input())); });

    expect_eq(failure.code, "UNVERIFIED_URL", "code");
    expect(failure.stage == Stage::Validation, "stage");
    expect_eq(post.call_count(), 3U, "requests: nothing is retried");
}

TEST_CASE("ReviewPipeline: review reports a failure of the provider in the stage it happened in") {
    struct Case {
        const char* label;
        int replies_before_failure;
        Stage stage;
    };
    const Case cases[] = {
        {"research", 0, Stage::Research},
        {"critique", 1, Stage::Critique},
        {"arbitration", 2, Stage::Astra},
    };

    for (const Case& test : cases) {
        const CerrCapture quiet;
        FakePost post;
        if (test.replies_before_failure > 0) {
            post.reply(fable_reply("research"));
        }
        if (test.replies_before_failure > 1) {
            post.reply(fable_reply("critique"));
        }
        post.fail("HTTP_429");

        const auto failure = failure_of([&] { static_cast<void>(review(post, default_input())); });

        expect_eq(failure.code, "HTTP_429", test.label);
        expect_eq(static_cast<int>(failure.stage), static_cast<int>(test.stage), test.label);
        expect_eq(
            post.call_count(),
            static_cast<std::size_t>(test.replies_before_failure + 1),
            test.label);
    }
}

TEST_CASE(
    "ReviewPipeline: review hides the details of an unexpected error behind a fixed message") {
    const CerrCapture quiet;
    FakePost post;
    post.respond_with(
        [](const PostRequest&) -> Value { throw std::runtime_error("secret internal detail"); });

    const auto failure = failure_of([&] { static_cast<void>(review(post, default_input())); });

    expect_eq(failure.code, "API_OR_PROTOCOL_ERROR", "code");
    expect_eq(
        std::string(failure.what()),
        "Provider API, transport or response processing error; no automatic retry",
        "message");
    expect(failure.stage == Stage::Research, "stage");
}

TEST_CASE(
    "ReviewPipeline: review ends with an uncertain answer when a successful search found nothing") {
    const CerrCapture quiet;
    FakePost post;
    post.reply(fable_reply_without_hits("Uncertain", "s1"))
        .reply(fable_reply_without_hits("Uncertain", "s2"))
        .reply(astra_reply("Not enough data to say."));

    const std::string answer = review(post, default_input());

    expect_eq(answer, "Not enough data to say.", "answer");
    expect_eq(
        items(member(astra_input_of(post.requests().at(2)), "evidence")).size(), 0U, "no sources");
}

TEST_CASE("ReviewPipeline: review accepts a link to a fetched source and gives Astra its text") {
    const CerrCapture quiet;
    FakePost post;
    const Value research = with_block(
        with_block(
            fable_reply("report", "s1"),
            fetch_result_block("https://example.org/doc", "Document", "Document text")),
        document_citation_block(0, "Document", "text"));
    post.reply(research)
        .reply(fable_reply("critique", "s2"))
        .reply(astra_reply("[Document](https://example.org/doc)"));

    const std::string answer = review(post, default_input());

    expect_eq(answer, "[Document](https://example.org/doc)", "answer");
    const Value evidence = member(astra_input_of(post.requests().at(2)), "evidence");
    Value document;
    for (const Value& entry : items(evidence)) {
        if (text_member(entry, "url") == "https://example.org/doc") {
            document = entry;
        }
    }
    expect_eq(text_member(document, "access_level"), "fetched_text_excerpt", "access level");
    expect_eq(items(member(document, "excerpts")).size(), 2U, "the page text and the citation");
}

TEST_CASE("ReviewPipeline: review tells the models the time of the review in UTC") {
    const CerrCapture quiet;
    FakePost post;
    script_reviews(post);

    static_cast<void>(review(post, default_input()));

    for (const PostRequest& request : post.requests()) {
        const Value input = request.url.find("anthropic") != std::string::npos
                                ? fable_input_of(request)
                                : astra_input_of(request);
        expect_eq(text_member(input, "as_of"), "2026-12-03T10:20:30Z", request.url);
    }
}

TEST_CASE("ReviewPipeline: review logs stages and failures to stderr but never the content") {
    CerrCapture log;
    FakePost post;
    post.reply(fable_reply("research SECRET-RESEARCH"))
        .reply(fable_reply("critique"))
        .reply(astra_reply("[fake](https://evil.example/)"));
    const ReviewInput input("SECRET-QUESTION", "SECRET-ANSWER", {}, true, "SECRET-REQUEST-ID");

    const auto failure = failure_of([&] { static_cast<void>(review(post, input)); });

    const std::string text = log.text();
    expect_contains(text, "Verify stage=fable_research elapsed_s=", "research summary");
    expect_contains(text, "Verify stage=fable_critique elapsed_s=", "critique summary");
    expect_contains(text, "Verify stage=astra elapsed_s=", "astra summary");
    expect_contains(text, "Verify failure stage=validation code=UNVERIFIED_URL\n", "failure line");
    for (const char* secret :
         {"SECRET-QUESTION",
          "SECRET-ANSWER",
          "SECRET-REQUEST-ID",
          "SECRET-RESEARCH",
          "evil.example",
          "test-anthropic-key",
          "test-openai-key"}) {
        expect(text.find(secret) == std::string::npos, std::string(secret) + " is not logged");
    }
    expect_eq(failure.code, "UNVERIFIED_URL", "code");
}

}  // namespace
