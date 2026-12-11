#include "services/config_loader.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "models/rates.hpp"
#include "text/blank.hpp"

namespace verify::services {
namespace {

constexpr std::string_view kDefaultClaudeModel = "claude-fable-5-2";
constexpr std::string_view kDefaultGeminiModel = "gemini-3.5-flash-lite";
constexpr std::string_view kDefaultDeepSeekModel = "deepseek-v4-pro";

constexpr std::string_view kDefaultLunaModel = "gpt-6.2-astra";
constexpr std::string_view kDefaultPromptsDirectory = "prompts";
constexpr std::string_view kDefaultLogFile = "verify.log";
constexpr std::size_t kMaxPromptBytes = 100000;




constexpr models::Rates kDefaultLunaRates{
    .input_per_million_tokens = 8.0,
    .output_per_million_tokens = 40.0,
};

constexpr double kMaxRate = 100000.0;


std::optional<std::string> environment_value(const char* name) {
    const char* value = std::getenv(name);
    if (value == nullptr || *value == '\0') {
        return std::nullopt;
    }
    return std::string(value);
}

std::string required_environment(const char* name) {
    if (std::optional<std::string> value = environment_value(name)) {
        return std::move(*value);
    }
    throw std::runtime_error(std::string("Missing environment: ") + name);
}

std::string environment_or(const char* name, std::string_view fallback) {
    if (std::optional<std::string> value = environment_value(name)) {
        return std::move(*value);
    }
    return std::string(fallback);
}

bool read_deepseek_web_search(bool fallback) {
    const std::optional<std::string> value = environment_value("DEEPSEEK_WEB_SEARCH");
    if (!value) {
        return fallback;
    }
    if (*value == "true" || *value == "false") {
        return *value == "true";
    }
    throw std::runtime_error("DEEPSEEK_WEB_SEARCH must be true or false");
}

std::string read_prompt(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Missing prompt file: " + path.string());
    }
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (text::is_blank(text) || text.size() > kMaxPromptBytes) {
        throw std::runtime_error("Invalid prompt file");
    }
    return text;
}

std::chrono::seconds read_stage_timeout() {
    const std::string text = environment_or(
        "VERIFY_STAGE_TIMEOUT_SECONDS", std::to_string(models::kDefaultStageTimeout.count()));
    long seconds = 0;
    std::size_t parsed = 0;
    try {
        seconds = std::stol(text, &parsed);
    } catch (const std::logic_error&) {
        parsed = 0;
    }
    if (parsed != text.size() || seconds < models::kMinStageTimeout.count() ||
        seconds > models::kMaxStageTimeout.count()) {
        throw std::runtime_error(
            "VERIFY_STAGE_TIMEOUT_SECONDS must be " +
            std::to_string(models::kMinStageTimeout.count()) + ".." +
            std::to_string(models::kMaxStageTimeout.count()));
    }
    return std::chrono::seconds(seconds);
}



std::optional<std::uint64_t> read_count(const char* name, std::uint64_t low, std::uint64_t high) {
    const std::optional<std::string> text = environment_value(name);
    if (!text) {
        return std::nullopt;
    }
    std::uint64_t number = 0;
    const char* const end = text->data() + text->size();
    const auto [stop, error] = std::from_chars(text->data(), end, number);
    if (error != std::errc() || stop != end || number < low || number > high) {
        throw std::runtime_error(
            std::string(name) + " must be " + std::to_string(low) + ".." + std::to_string(high));
    }
    return number;
}

bool is_digits(std::string_view text) {
    return !text.empty() &&
           std::ranges::all_of(text, [](char letter) { return letter >= '0' && letter <= '9'; });
}



std::optional<double> read_rate(const char* name) {
    const std::optional<std::string> text = environment_value(name);
    if (!text) {
        return std::nullopt;
    }
    const std::size_t dot = text->find('.');
    const std::string_view whole = std::string_view(*text).substr(0, dot);
    const bool plain = is_digits(whole) && (dot == std::string::npos ||
                                            is_digits(std::string_view(*text).substr(dot + 1)));
    const double rate = plain ? std::strtod(text->c_str(), nullptr) : -1.0;
    if (rate < 0.0 || rate > kMaxRate) {
        throw std::runtime_error(
            std::string(name) + " must be a price in US dollars, from 0 to " +
            std::to_string(static_cast<int>(kMaxRate)));
    }
    return rate;
}




std::optional<models::Rates> read_rates(
    const char* input_name,
    const char* output_name,
    const std::optional<double>& searches,
    bool is_default_model,
    const models::Rates& list_prices) {
    const std::optional<double> input = read_rate(input_name);
    const std::optional<double> output = read_rate(output_name);
    if (input.has_value() != output.has_value()) {
        throw std::runtime_error(
            std::string(input_name) + " and " + output_name + " must be given together");
    }
    if (!input) {
        if (!is_default_model) {
            return std::nullopt;
        }
        models::Rates rates = list_prices;
        rates.per_thousand_searches = searches.value_or(list_prices.per_thousand_searches);
        return rates;
    }
    return models::Rates{
        .input_per_million_tokens = *input,
        .output_per_million_tokens = *output,
        .per_thousand_searches = searches.value_or(list_prices.per_thousand_searches),
    };
}

}

models::Config load_config() {
    const std::filesystem::path prompts =
        environment_or("VERIFY_PROMPTS_DIR", kDefaultPromptsDirectory);
    models::Config config;
    config.anthropic_key = required_environment("ANTHROPIC_API_KEY");
    config.claude_model = environment_or("CLAUDE_MODEL", kDefaultClaudeModel);
    config.search_tool = "web_search_20260318";
    config.fetch_tool = "web_fetch_20260318";
    config.critique_prompt = read_prompt(prompts / "claude_critique.txt");
    config.openai_key = required_environment("OPENAI_API_KEY");
    config.deepseek_key = required_environment("DEEPSEEK_API_KEY");
    config.gemini_key = required_environment("GEMINI_API_KEY");
    config.deepseek_model = environment_or("DEEPSEEK_MODEL", kDefaultDeepSeekModel);
    config.gemini_model = environment_or("GEMINI_MODEL", kDefaultGeminiModel);
    if (!std::ranges::all_of(
            config.gemini_model,
            [](char c) {
                return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                       c == '-' || c == '_' || c == '.';
            }) ||
        config.gemini_model == "." || config.gemini_model == "..") {
        throw std::runtime_error("GEMINI_MODEL must be a single model name");
    }
    config.deepseek_web_search = read_deepseek_web_search(config.deepseek_web_search);
    if (!config.deepseek_web_search) {
        throw std::runtime_error("DEEPSEEK_WEB_SEARCH must be true");
    }
    config.luna_model = environment_or("OPENAI_LUNA_MODEL", kDefaultLunaModel);
    config.deepseek_prompt = read_prompt(prompts / "deepseek_critique.txt");
    config.gemini_prompt = read_prompt(prompts / "gemini_critique.txt");
    config.luna_prompt = read_prompt(prompts / "complete.txt");
    config.stage_timeout = read_stage_timeout();
    config.log_file = environment_or("VERIFY_LOG_FILE", kDefaultLogFile);
    config.poll_wait = std::chrono::seconds(static_cast<std::chrono::seconds::rep>(
        read_count(
            "VERIFY_POLL_WAIT_SECONDS",
            static_cast<std::uint64_t>(models::kMinPollWait.count()),
            static_cast<std::uint64_t>(models::kMaxPollWait.count()))
            .value_or(static_cast<std::uint64_t>(models::kDefaultPollWait.count()))));
    config.rates.luna = read_rates(
        "LUNA_INPUT_USD_PER_MTOK",
        "LUNA_OUTPUT_USD_PER_MTOK",
        std::nullopt,
        config.luna_model == kDefaultLunaModel,
        kDefaultLunaRates);
    return config;
}

}
