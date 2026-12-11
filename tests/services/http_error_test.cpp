#include "services/http_error.hpp"

#include <cstddef>
#include <string>

#include "models/provider.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::models::Provider;
using verify::services::http_error;
using verify::services::UpstreamError;

constexpr const char* kClaudeCreditBody =
    R"({"type":"error","error":{"type":"invalid_request_error","message":"Your credit balance is too low to access the Anthropic API. Please go to Plans & Billing to upgrade or purchase credits."}})";
constexpr const char* kClaudeLimitBody =
    R"({"type":"error","error":{"type":"invalid_request_error","message":"You have reached your specified API usage limits. You will regain access on 2026-12-31 at 00:00 UTC."}})";
constexpr const char* kOpenAiQuotaBody =
    R"({"error":{"message":"You exceeded your current quota, please check your plan and billing details.","type":"insufficient_quota","param":null,"code":"insufficient_quota"}})";

constexpr const char* kClaudeCreditMessage =
    "Claude API refused the request: the credit balance of the Anthropic account is too low; add "
    "credit in the Anthropic Console (Plans & Billing)";
constexpr const char* kClaudeLimitMessage =
    "Claude API refused the request: the usage limit of the Anthropic organization is reached; "
    "raise it or wait for the reset in the Anthropic Console (Limits)";
constexpr const char* kOpenAiQuotaMessage =
    "OpenAI API refused the request: the quota of the OpenAI account is exhausted; add credit or "
    "raise the limit in the OpenAI Platform (Billing)";

/// The message of the failure that an answer of `provider` with `status` and `body` amounts to.
std::string message_of(Provider provider, long status, const std::string& body) {
    return http_error(provider, status, body).what();
}

TEST_CASE("http_error: recognizes the refusals that only the owner of the account can lift") {
    struct Case {
        const char* label;
        Provider provider;
        long status;
        const char* body;
        const char* code;
        const char* message;
    };
    const Case cases[] = {
        {"Claude: credit balance too low",
         Provider::Claude,
         400,
         kClaudeCreditBody,
         "CREDIT_EXHAUSTED",
         kClaudeCreditMessage},
        {"Claude: usage limit reached",
         Provider::Claude,
         400,
         kClaudeLimitBody,
         "USAGE_LIMIT_REACHED",
         kClaudeLimitMessage},
        {"OpenAI: quota named in the code and the type",
         Provider::OpenAI,
         429,
         kOpenAiQuotaBody,
         "CREDIT_EXHAUSTED",
         kOpenAiQuotaMessage},
        {"OpenAI: quota named in the type only",
         Provider::OpenAI,
         429,
         R"({"error":{"type":"insufficient_quota"}})",
         "CREDIT_EXHAUSTED",
         kOpenAiQuotaMessage},
        {"OpenAI: quota named in the code only",
         Provider::OpenAI,
         429,
         R"({"error":{"code":"insufficient_quota"}})",
         "CREDIT_EXHAUSTED",
         kOpenAiQuotaMessage},
    };

    for (const Case& test : cases) {
        const UpstreamError error = http_error(test.provider, test.status, test.body);

        expect_eq(error.code, test.code, test.label);
        expect_eq(std::string(error.what()), test.message, test.label);
    }
}

TEST_CASE("http_error: matches the phrases of Claude whatever their letter case") {
    const std::string body =
        R"({"error":{"message":"YOUR CREDIT BALANCE IS TOO LOW to access the Anthropic API."}})";

    const UpstreamError error = http_error(Provider::Claude, 400, body);

    expect_eq(error.code, "CREDIT_EXHAUSTED", "code");
}

TEST_CASE("http_error: never repeats the text of the provider") {
    struct Case {
        const char* label;
        Provider provider;
        long status;
        const char* body;
        const char* message;
    };
    const Case cases[] = {
        {"a recognized credit refusal with more text after the phrase",
         Provider::Claude,
         400,
         R"({"error":{"message":"Your credit balance is too low. SECRET-TEXT"}})",
         kClaudeCreditMessage},
        {"a recognized usage limit with its date",
         Provider::Claude,
         400,
         kClaudeLimitBody,
         kClaudeLimitMessage},
        {"a message of Claude that is not recognized",
         Provider::Claude,
         400,
         R"({"error":{"type":"invalid_request_error","message":"messages.0.content: SECRET-TEXT"}})",
         "Claude HTTP 400 (invalid_request_error)"},
        {"a message of OpenAI that is not recognized",
         Provider::OpenAI,
         400,
         R"({"error":{"message":"SECRET-TEXT","type":"invalid_request_error","code":"context_length_exceeded"}})",
         "OpenAI HTTP 400 (context_length_exceeded)"},
    };

    for (const Case& test : cases) {
        expect_eq(message_of(test.provider, test.status, test.body), test.message, test.label);
    }
}

TEST_CASE("http_error: names the kind of any other error") {
    struct Case {
        const char* label;
        Provider provider;
        long status;
        const char* body;
        const char* code;
        const char* message;
    };
    const Case cases[] = {
        {"Claude overloaded",
         Provider::Claude,
         529,
         R"({"type":"error","error":{"type":"overloaded_error","message":"Overloaded"}})",
         "HTTP_529",
         "Claude HTTP 529 (overloaded_error)"},
        {"Claude rejects the key",
         Provider::Claude,
         401,
         R"({"type":"error","error":{"type":"authentication_error","message":"invalid x-api-key"}})",
         "HTTP_401",
         "Claude HTTP 401 (authentication_error)"},
        {"OpenAI rate limit: the code is more specific than the type",
         Provider::OpenAI,
         429,
         R"({"error":{"message":"Rate limit reached","type":"requests","param":null,"code":"rate_limit_exceeded"}})",
         "HTTP_429",
         "OpenAI HTTP 429 (rate_limit_exceeded)"},
        {"OpenAI server error: no code, so the type",
         Provider::OpenAI,
         500,
         R"({"error":{"message":"The server had an error","type":"server_error","param":null,"code":null}})",
         "HTTP_500",
         "OpenAI HTTP 500 (server_error)"},
    };

    for (const Case& test : cases) {
        const UpstreamError error = http_error(test.provider, test.status, test.body);

        expect_eq(error.code, test.code, test.label);
        expect_eq(std::string(error.what()), test.message, test.label);
    }
}

TEST_CASE("http_error: gives only the status when the body names no kind") {
    struct Case {
        const char* label;
        const char* body;
    };
    const Case cases[] = {
        {"an empty body", ""},
        {"a page that is not JSON", "<html><body>Bad Gateway</body></html>"},
        {"a JSON array", "[1,2]"},
        {"a JSON object without an error", R"({"status":"failed"})"},
        {"an error that is a string", R"({"error":"boom"})"},
        {"a kind with capitals, a colon and a space",
         R"({"error":{"type":"Bad: SECRET-TEXT","message":"SECRET-TEXT"}})"},
        {"a kind that is not text", R"({"error":{"type":503,"code":false}})"},
        {"an error without any field", R"({"error":{}})"},
    };

    for (const Case& test : cases) {
        expect_eq(message_of(Provider::Claude, 502, test.body), "Claude HTTP 502", test.label);
    }
}

TEST_CASE("http_error: counts the signs of one provider for that provider only") {
    expect_eq(
        message_of(Provider::Claude, 429, R"({"error":{"type":"insufficient_quota"}})"),
        "Claude HTTP 429 (insufficient_quota)",
        "the quota sign of OpenAI in an answer of Claude");
    expect_eq(
        message_of(Provider::OpenAI, 400, kClaudeCreditBody),
        "OpenAI HTTP 400 (invalid_request_error)",
        "the credit phrase of Claude in an answer of OpenAI");
}

TEST_CASE("http_error: reads a body of exactly 64 KiB but not a byte more") {
    const std::string prefix = R"({"error":{"message":"credit balance is too low","pad":")";
    const std::string suffix = R"("}})";
    const std::size_t limit = std::size_t{64} * 1024;
    const std::string at_limit =
        prefix + std::string(limit - prefix.size() - suffix.size(), 'x') + suffix;
    const std::string over_limit =
        prefix + std::string(limit + 1 - prefix.size() - suffix.size(), 'x') + suffix;

    expect_eq(http_error(Provider::Claude, 400, at_limit).code, "CREDIT_EXHAUSTED", "at the limit");
    expect_eq(http_error(Provider::Claude, 400, over_limit).code, "HTTP_400", "one byte over");
}

TEST_CASE("http_error: keeps the status and what the provider said, for the log file only") {
    const UpstreamError error = http_error(Provider::Claude, 400, kClaudeCreditBody);

    expect_eq(error.http_status, 400, "status");
    expect_eq(error.provider_error_type, "invalid_request_error", "type");
    expect_eq(
        error.provider_message,
        "Your credit balance is too low to access the Anthropic API. Please go to Plans & "
        "Billing to upgrade or purchase credits.",
        "message");
    expect_eq(error.request_id, "", "the headers are not its business");
    expect_eq(
        std::string(error.what()).find("Please go to Plans"),
        std::string::npos,
        "none of it in the message of the error");
}

TEST_CASE("http_error: gives the type as the provider wrote it, the code before the type") {
    struct Case {
        const char* label;
        const char* body;
        const char* type;
    };
    const Case cases[] = {
        {"a code and a type",
         R"({"error":{"type":"requests","code":"rate_limit_exceeded"}})",
         "rate_limit_exceeded"},
        {"a null code and a type",
         R"({"error":{"type":"server_error","code":null}})",
         "server_error"},
        {"a type that is not an identifier, as written",
         R"({"error":{"type":"Bad Type: x"}})",
         "Bad Type: x"},
        {"neither", R"({"error":{"message":"m"}})", ""},
    };

    for (const Case& test : cases) {
        expect_eq(
            http_error(Provider::OpenAI, 500, test.body).provider_error_type,
            test.type,
            test.label);
    }
}

TEST_CASE("http_error: keeps at most 4096 bytes of the message of the provider") {
    const std::string body = R"({"error":{"message":")" + std::string(5000, 'm') + R"("}})";

    const UpstreamError error = http_error(Provider::Claude, 500, body);

    expect_eq(error.provider_message, std::string(4096, 'm'), "the message");
}

TEST_CASE("http_error: has nothing of the provider to keep when the body says nothing") {
    const UpstreamError error = http_error(Provider::Claude, 502, "<html>Bad Gateway</html>");

    expect_eq(error.http_status, 502, "status");
    expect_eq(error.provider_error_type, "", "type");
    expect_eq(error.provider_message, "", "message");
}

TEST_CASE("http_error: does not classify a DeepSeek refusal as another provider's quota error") {
    const auto claude = http_error(Provider::DeepSeek, 400, kClaudeCreditBody);
    const auto openai = http_error(
        Provider::DeepSeek, 429, R"({"error":{"code":"insufficient_quota","message":"private"}})");

    expect_eq(claude.code, "HTTP_400", "Anthropic phrase is not special for DeepSeek");
    expect_eq(openai.code, "HTTP_429", "OpenAI code is not special for DeepSeek");
    expect_eq(openai.what(), std::string("DeepSeek HTTP 429 (insufficient_quota)"), "safe message");
}

}  // namespace
