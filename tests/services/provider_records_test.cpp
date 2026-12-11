#include "services/provider_records.hpp"

#include <chrono>
#include <cstdint>

#include "models/provider.hpp"
#include "models/stage.hpp"
#include "services/upstream_error.hpp"
#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using verify::models::Provider;
using verify::models::Stage;
using verify::services::failure_record;
using verify::services::PostRequest;
using verify::services::ProviderRecord;
using verify::services::success_record;
using verify::services::UpstreamError;
using verify::test_support::parse;

constexpr std::chrono::milliseconds kElapsed{1500};

PostRequest request_of(Provider provider, Stage stage) {
    PostRequest request;
    request.provider = provider;
    request.stage = stage;
    return request;
}

TEST_CASE("success_record: says why Claude stopped and what the answer used") {
    const auto response = parse(
        R"({"stop_reason":"pause_turn","usage":{"input_tokens":1200,"output_tokens":3400,"server_tool_use":{"web_search_requests":3}}})");

    const ProviderRecord record = success_record(
        request_of(Provider::Claude, Stage::Critique), 200, "req_1", kElapsed, response);

    expect(record.provider == Provider::Claude, "provider");
    expect(record.stage == Stage::Critique, "stage");
    expect_eq(record.status, 200, "status");
    expect_eq(record.elapsed, kElapsed, "elapsed");
    expect_eq(record.code, "", "no code: it is a success");
    expect_eq(record.reason, "pause_turn", "reason");
    expect_eq(record.request_id, "req_1", "request id");
    expect_eq(record.usage.input_tokens, std::uint64_t{1200}, "input tokens");
    expect_eq(record.usage.output_tokens, std::uint64_t{3400}, "output tokens");
    expect_eq(record.usage.web_searches, std::uint64_t{3}, "web searches");
}

TEST_CASE("success_record and failure_record carry the stage of the request, whichever it is") {
    const UpstreamError error("TIMEOUT", "Claude transport error");

    for (const Stage stage : {Stage::Critique, Stage::DeepSeek, Stage::Validation}) {
        const ProviderRecord success =
            success_record(request_of(Provider::Claude, stage), 200, "", kElapsed, parse("{}"));
        const ProviderRecord failure =
            failure_record(request_of(Provider::Claude, stage), kElapsed, error);

        expect(success.stage == stage, "the stage of a success");
        expect(failure.stage == stage, "the stage of a failure");
    }
}

TEST_CASE("success_record: records Gemini completion and usage from its native metadata") {
    const auto response = parse(
        R"({"finishReason":"STOP","usageMetadata":{"promptTokenCount":50,)"
        R"("candidatesTokenCount":7,"thoughtsTokenCount":3},)"
        R"("groundingMetadata":{"webSearchQueries":["one query","two queries"]}})");

    const ProviderRecord record = success_record(
        request_of(Provider::Gemini, Stage::Gemini), 200, "gemini-id", kElapsed, response);

    expect(record.stage == Stage::Gemini, "Gemini stage");
    expect_eq(record.reason, "STOP", "Gemini finish reason");
    expect_eq(record.usage.input_tokens, std::uint64_t{50}, "input tokens");
    expect_eq(record.usage.output_tokens, std::uint64_t{10}, "answer and thinking tokens");
    expect_eq(record.usage.web_searches, std::uint64_t{2}, "Google Search queries");
    expect_eq(record.request_id, "gemini-id", "request id");
}

TEST_CASE("success_record: says why OpenAI stopped") {
    struct Case {
        const char* label;
        const char* response;
        const char* reason;
    };
    const Case cases[] = {
        {"completed", R"({"status":"completed"})", "completed"},
        {"incomplete, with its reason",
         R"({"status":"incomplete","incomplete_details":{"reason":"max_output_tokens"}})",
         "incomplete: max_output_tokens"},
        {"incomplete, without a reason", R"({"status":"incomplete"})", "incomplete"},
    };

    for (const Case& test : cases) {
        const ProviderRecord record = success_record(
            request_of(Provider::OpenAI, Stage::Luna), 200, "", kElapsed, parse(test.response));

        expect_eq(record.reason, test.reason, test.label);
    }
}

TEST_CASE("success_record: reads the usage of OpenAI and has no web searches for it") {
    const auto response =
        parse(R"({"status":"completed","usage":{"input_tokens":50,"output_tokens":7}})");

    const ProviderRecord record =
        success_record(request_of(Provider::OpenAI, Stage::Luna), 200, "x-1", kElapsed, response);

    expect_eq(record.usage.input_tokens, std::uint64_t{50}, "input tokens");
    expect_eq(record.usage.output_tokens, std::uint64_t{7}, "output tokens");
    expect_eq(record.usage.web_searches, std::uint64_t{0}, "web searches");
    expect_eq(record.request_id, "x-1", "request id");
}

TEST_CASE("success_record: reads DeepSeek searches from the provider's tool usage") {
    const auto response = parse(
        R"({"status":"completed","usage":{"input_tokens":50,"output_tokens":7,)"
        R"("server_tool_use":{"tool_search":3,"tool_fetch":2}}})");

    const ProviderRecord record = success_record(
        request_of(Provider::DeepSeek, Stage::DeepSeek), 200, "ds-1", kElapsed, response);

    expect(record.provider == Provider::DeepSeek, "provider");
    expect(record.stage == Stage::DeepSeek, "stage");
    expect_eq(record.usage.web_searches, std::uint64_t{3}, "search queries");
    expect_eq(record.request_id, "ds-1", "request ID");
}

TEST_CASE("success_record: records an external search without leaking query or findings") {
    PostRequest request = request_of(Provider::DeepSeek, Stage::Gemini);
    request.url = "https://api.deepseek.com/v1/tools/search";
    request.body = R"({"query":"PRIVATE-QUERY","count":5})";
    request.suppress_provider_message = true;
    const auto response = parse(
        R"({"results":[{"url":"https://example.org/private","snippet":"PRIVATE-FINDING"}]})");

    const auto record = success_record(request, 200, "search-1", kElapsed, response);

    expect(record.provider == Provider::DeepSeek, "actual search provider");
    expect(record.stage == Stage::Gemini, "search owner");
    expect_eq(record.request_id, "search-1", "request ID");
    expect_eq(record.reason, "search_completed", "fixed reason");
    expect_eq(record.usage.web_searches, std::uint64_t{1}, "one search request");
}

TEST_CASE("failure_record: omits external search errors that could echo the query") {
    PostRequest request = request_of(Provider::DeepSeek, Stage::Gemini);
    request.suppress_provider_message = true;
    UpstreamError error("HTTP_429", "provider error");
    error.http_status = 429;
    error.provider_message = "Rejected PRIVATE-QUERY";

    const auto record = failure_record(request, kElapsed, error);

    expect_eq(record.status, 429, "quota error");
    expect_eq(record.code, "HTTP_429", "failure code");
    expect_eq(record.reason, "Search request failed", "fixed reason");
}

TEST_CASE("success_record: keeps the status the answer had") {
    const ProviderRecord record = success_record(
        request_of(Provider::Claude, Stage::Critique), 202, "", kElapsed, parse("{}"));

    expect_eq(record.status, 202, "status");
}

TEST_CASE("success_record: leaves out what the response does not say") {
    const ProviderRecord record = success_record(
        request_of(Provider::Claude, Stage::Critique), 200, "", kElapsed, parse("{}"));

    expect_eq(record.reason, "", "reason");
    expect_eq(record.request_id, "", "request id");
    expect_eq(record.usage.input_tokens, std::uint64_t{0}, "input tokens");
    expect_eq(record.usage.output_tokens, std::uint64_t{0}, "output tokens");
    expect_eq(record.usage.web_searches, std::uint64_t{0}, "web searches");
}

TEST_CASE("failure_record: carries the code, the status and what the provider said") {
    UpstreamError error("CREDIT_EXHAUSTED", "Claude API refused the request: fixed text");
    error.http_status = 400;
    error.request_id = "req_2";
    error.provider_error_type = "invalid_request_error";
    error.provider_message = "Your credit balance is too low";

    const ProviderRecord record =
        failure_record(request_of(Provider::Claude, Stage::Critique), kElapsed, error);

    expect(record.provider == Provider::Claude, "provider");
    expect(record.stage == Stage::Critique, "stage");
    expect_eq(record.status, 400, "status");
    expect_eq(record.elapsed, kElapsed, "elapsed");
    expect_eq(record.code, "CREDIT_EXHAUSTED", "code");
    expect_eq(record.error_type, "invalid_request_error", "error type");
    expect_eq(record.reason, "Your credit balance is too low", "reason is the provider's own");
    expect_eq(record.request_id, "req_2", "request id");
    expect_eq(record.usage.input_tokens, std::uint64_t{0}, "no tokens");
}

TEST_CASE("failure_record: carries what a stream that broke off had counted") {
    UpstreamError error("STREAM_ERROR", "Claude stream failed");
    error.http_status = 200;
    error.usage = {.input_tokens = 4200, .output_tokens = 1, .web_searches = 2};

    const ProviderRecord record =
        failure_record(request_of(Provider::Claude, Stage::Critique), kElapsed, error);

    expect_eq(record.usage.input_tokens, std::uint64_t{4200}, "input tokens");
    expect_eq(record.usage.output_tokens, std::uint64_t{1}, "output tokens");
    expect_eq(record.usage.web_searches, std::uint64_t{2}, "web searches");
}

TEST_CASE("failure_record: calls the usage of a Claude stream that broke off a lower bound") {
    UpstreamError error("TIMEOUT", "Claude transport error");
    error.http_status = 200;
    error.usage = {.input_tokens = 29, .output_tokens = 2};

    const ProviderRecord record =
        failure_record(request_of(Provider::Claude, Stage::Critique), kElapsed, error);

    expect(record.usage_is_partial, "the output tokens come at the end of the stream");
}

TEST_CASE("failure_record: does not call the usage of an OpenAI response a lower bound") {
    UpstreamError error("INCOMPLETE_RESPONSE", "OpenAI response is incomplete");
    error.http_status = 200;
    error.usage = {.input_tokens = 1200, .output_tokens = 128000};

    const ProviderRecord record =
        failure_record(request_of(Provider::OpenAI, Stage::Luna), kElapsed, error);

    expect(!record.usage_is_partial, "the final event reports the whole usage");
    expect_eq(record.usage.output_tokens, std::uint64_t{128000}, "and it is kept");
}

TEST_CASE("failure_record: has no lower bound to point out when no usage was counted") {
    const UpstreamError error("HTTP_429", "Claude API refused the request");

    const ProviderRecord record =
        failure_record(request_of(Provider::Claude, Stage::Critique), kElapsed, error);

    expect(!record.usage_is_partial, "nothing was counted");
}

TEST_CASE("success_record: never calls the usage of an answer a lower bound") {
    const ProviderRecord record = success_record(
        request_of(Provider::Claude, Stage::Critique),
        200,
        "",
        kElapsed,
        parse(R"({"usage":{"input_tokens":5,"output_tokens":6}})"));

    expect(!record.usage_is_partial, "the answer is complete");
}

TEST_CASE("failure_record: falls back to the message of Verify when the provider said nothing") {
    const UpstreamError error("HTTP_TRANSPORT", "Claude transport error: Timeout was reached");

    const ProviderRecord record =
        failure_record(request_of(Provider::Claude, Stage::Critique), kElapsed, error);

    expect_eq(record.status, 0, "no answer, no status");
    expect_eq(record.code, "HTTP_TRANSPORT", "code");
    expect_eq(record.reason, "Claude transport error: Timeout was reached", "reason");
    expect_eq(record.error_type, "", "error type");
    expect_eq(record.request_id, "", "request id");
}

}  // namespace
