#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "models/rate_card.hpp"

namespace verify::models {


inline constexpr std::chrono::seconds kMinStageTimeout{60};
inline constexpr std::chrono::seconds kMaxStageTimeout{86400};
inline constexpr std::chrono::seconds kDefaultStageTimeout{1800};



inline constexpr std::chrono::seconds kMinPollWait{1};
inline constexpr std::chrono::seconds kMaxPollWait{100};
inline constexpr std::chrono::seconds kDefaultPollWait{100};


inline constexpr std::array<std::string_view, 5> kClaudeEfforts{
    "low", "medium", "high", "xhigh", "max"};
inline constexpr std::string_view kDefaultClaudeEffort = "low";


inline constexpr std::uint64_t kMinToolUses = 1;
inline constexpr std::uint64_t kMaxToolUses = 1000;
inline constexpr std::uint64_t kMinStageTokenBudget = 1000;
inline constexpr std::uint64_t kMaxStageTokenBudget = 1'000'000'000;


struct Config {
    std::string anthropic_key;
    std::string openai_key;
    std::string deepseek_key;
    std::string gemini_key;
    std::string claude_model;
    std::string deepseek_model;
    std::string gemini_model;
    bool deepseek_web_search = true;
    std::string luna_model;
    std::string search_tool;
    std::string fetch_tool;
    std::string critique_prompt;
    std::string deepseek_prompt;
    std::string gemini_prompt;
    std::string luna_prompt;

    std::chrono::seconds stage_timeout{kDefaultStageTimeout};

    std::filesystem::path log_file;

    std::chrono::seconds poll_wait{kDefaultPollWait};

    std::string claude_effort{kDefaultClaudeEffort};

    std::optional<std::uint64_t> search_max_uses{};
    std::optional<std::uint64_t> fetch_max_uses{};



    std::optional<std::uint64_t> stage_token_budget{};


    RateCard rates{};
};

}
