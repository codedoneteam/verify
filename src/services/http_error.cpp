#include "services/http_error.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <optional>
#include <string>

#include "json/access.hpp"
#include "text/identifier.hpp"

namespace verify::services {
namespace {


constexpr std::size_t kMaxErrorBodyBytes = std::size_t{64} * 1024;

constexpr std::string_view kCreditExhausted = "CREDIT_EXHAUSTED";
constexpr std::string_view kUsageLimitReached = "USAGE_LIMIT_REACHED";


constexpr std::string_view kClaudeCreditPhrase = "credit balance is too low";
constexpr std::string_view kClaudeLimitPhrase = "reached your specified api usage limits";

constexpr std::string_view kOpenAiQuotaCode = "insufficient_quota";

constexpr std::string_view kClaudeCreditReason =
    "the credit balance of the Anthropic account is too low; add credit in the Anthropic Console "
    "(Plans & Billing)";
constexpr std::string_view kClaudeLimitReason =
    "the usage limit of the Anthropic organization is reached; raise it or wait for the reset in "
    "the Anthropic Console (Limits)";
constexpr std::string_view kOpenAiQuotaReason =
    "the quota of the OpenAI account is exhausted; add credit or raise the limit in the OpenAI "
    "Platform (Billing)";


json::Value error_object(std::string_view body) {
    if (body.size() > kMaxErrorBodyBytes) {
        return {};
    }
    boost::system::error_code error;
    const json::Value parsed = boost::json::parse(body, error);
    if (error) {
        return {};
    }
    return json::member(parsed, "error");
}

std::string lower_case(std::string_view text) {
    std::string lowered(text);
    std::ranges::transform(lowered, lowered.begin(), [](char letter) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    });
    return lowered;
}

UpstreamError refused(std::string_view code, models::Provider provider, std::string_view reason) {
    return {
        std::string(code),
        std::string(models::provider_name(provider)) +
            " API refused the request: " + std::string(reason)};
}



std::optional<UpstreamError> known_refusal(models::Provider provider, const json::Value& error) {
    if (provider == models::Provider::OpenAI) {
        if (json::text_member(error, "code") == kOpenAiQuotaCode ||
            json::text_member(error, "type") == kOpenAiQuotaCode) {
            return refused(kCreditExhausted, provider, kOpenAiQuotaReason);
        }
        return std::nullopt;
    }
    if (provider != models::Provider::Claude) {
        return std::nullopt;
    }
    const std::string message = lower_case(json::text_member(error, "message"));
    if (message.find(kClaudeCreditPhrase) != std::string::npos) {
        return refused(kCreditExhausted, provider, kClaudeCreditReason);
    }
    if (message.find(kClaudeLimitPhrase) != std::string::npos) {
        return refused(kUsageLimitReached, provider, kClaudeLimitReason);
    }
    return std::nullopt;
}



std::string error_kind(const json::Value& error) {
    const std::array<std::string, 2> kinds{
        json::text_member(error, "code"),
        json::text_member(error, "type"),
    };
    for (const std::string& kind : kinds) {
        if (text::is_identifier(kind)) {
            return kind;
        }
    }
    return {};
}



UpstreamError plain_failure(models::Provider provider, long status, const json::Value& error) {
    std::string message =
        std::string(models::provider_name(provider)) + " HTTP " + std::to_string(status);
    if (const std::string kind = error_kind(error); !kind.empty()) {
        message += " (" + kind + ")";
    }
    return {"HTTP_" + std::to_string(status), message};
}


std::string provider_error_type(const json::Value& error) {
    const std::string code = json::text_member(error, "code");
    return code.empty() ? json::text_member(error, "type") : code;
}

}

UpstreamError http_error(models::Provider provider, long status, std::string_view body) {
    const json::Value error = error_object(body);
    UpstreamError failure =
        known_refusal(provider, error).value_or(plain_failure(provider, status, error));
    failure.http_status = static_cast<int>(status);
    failure.provider_error_type = provider_error_type(error);
    failure.provider_message = json::text_member(error, "message").substr(0, kMaxProviderTextBytes);
    return failure;
}

}
