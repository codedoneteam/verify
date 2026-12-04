#pragma once

#include <chrono>
#include <string>

namespace verify::models {

/// Allowed range and default of the time limit of one review stage.
inline constexpr std::chrono::seconds kMinStageTimeout{60};
inline constexpr std::chrono::seconds kMaxStageTimeout{86400};
inline constexpr std::chrono::seconds kDefaultStageTimeout{1800};

/// Credentials, model names, prompts and limits the server runs with.
struct Config {
    std::string anthropic_key;
    std::string openai_key;
    std::string claude_model;
    std::string openai_model;
    std::string search_tool;  ///< Type of Anthropic's native Web Search tool.
    std::string fetch_tool;   ///< Type of Anthropic's native Web Fetch tool.
    std::string research_prompt;
    std::string critique_prompt;
    std::string astra_prompt;
    /// Technical time limit of one stage. It is not a spending limit.
    std::chrono::seconds stage_timeout{kDefaultStageTimeout};
};

}  // namespace verify::models
