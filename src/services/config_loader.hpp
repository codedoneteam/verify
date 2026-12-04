#pragma once

#include "models/config.hpp"

namespace verify::services {

/// Reads the settings from the environment and the prompt files.
///
/// Required: ANTHROPIC_API_KEY and OPENAI_API_KEY. Optional: CLAUDE_MODEL, OPENAI_MODEL,
/// CLAUDE_WEB_SEARCH_TOOL, CLAUDE_WEB_FETCH_TOOL, VERIFY_STAGE_TIMEOUT_SECONDS (60..86400) and
/// VERIFY_PROMPTS_DIR (default `prompts`, relative to the working directory), which must hold
/// fable_research.txt, fable_critique.txt and astra.txt. An empty variable counts as unset.
///
/// @throws std::runtime_error naming the first setting that is missing or invalid.
[[nodiscard]] models::Config load_config();

}  // namespace verify::services
