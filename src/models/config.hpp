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

/// Allowed range and default of the time limit of one review stage.
inline constexpr std::chrono::seconds kMinStageTimeout{60};
inline constexpr std::chrono::seconds kMaxStageTimeout{86400};
inline constexpr std::chrono::seconds kDefaultStageTimeout{1800};

/// Allowed range and default of how long `get_review` waits before it returns `pending`.
/// The tunnel gives each request 120 seconds, including queue time and response delivery.
inline constexpr std::chrono::seconds kMinPollWait{1};
inline constexpr std::chrono::seconds kMaxPollWait{100};
inline constexpr std::chrono::seconds kDefaultPollWait{100};

/// The efforts of `output_config` that the Messages API knows, and the one Verify has always used.
inline constexpr std::array<std::string_view, 5> kClaudeEfforts{
    "low", "medium", "high", "xhigh", "max"};
inline constexpr std::string_view kDefaultClaudeEffort = "low";

/// Allowed range of `max_uses` of a tool, and of the token budget of a Claude stage.
inline constexpr std::uint64_t kMinToolUses = 1;
inline constexpr std::uint64_t kMaxToolUses = 1000;
inline constexpr std::uint64_t kMinStageTokenBudget = 1000;
inline constexpr std::uint64_t kMaxStageTokenBudget = 1'000'000'000;

/// Credentials, model names, prompts and limits the server runs with.
struct Config {
    std::string anthropic_key;
    std::string openai_key;
    std::string claude_model;
    std::string openai_model;
    std::string luna_model;
    std::string search_tool;      ///< Type of Anthropic's native Web Search tool.
    std::string fetch_tool;       ///< Type of Anthropic's native Web Fetch tool.
    std::string critique_prompt;  ///< `claude_critique.txt`: the system prompt of the Claude stage.
    std::string openai_prompt;    ///< `openai.txt`: the instructions of the Astra critique.
    std::string luna_prompt;      ///< `luna.txt`: instructions for combining both critiques.
    /// Technical time limit of one stage. It is not a spending limit.
    std::chrono::seconds stage_timeout{kDefaultStageTimeout};
    /// The file that gets a line for every request to a provider (`verify.log`); empty means none.
    std::filesystem::path log_file;
    /// How long `get_review` waits for a running job.
    std::chrono::seconds poll_wait{kDefaultPollWait};
    /// `output_config.effort` of every Claude request, one of `kClaudeEfforts`.
    std::string claude_effort{kDefaultClaudeEffort};
    /// `max_uses` of the Web Search and the Web Fetch tool; unset means the tool has no cap.
    std::optional<std::uint64_t> search_max_uses{};
    std::optional<std::uint64_t> fetch_max_uses{};
    /// The most tokens, input and output of all its API responses together, that one Claude stage
    /// may spend; unset means no budget. It limits what a stage asks for and whether it goes on,
    /// not what a single request costs: the size of a request is known only once it is answered.
    std::optional<std::uint64_t> stage_token_budget{};
    /// What Claude and OpenAI charge; a provider without prices has no cost in the log.
    RateCard rates{};
};

}  // namespace verify::models
