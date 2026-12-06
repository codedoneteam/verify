#pragma once

#include "models/config.hpp"

namespace verify::services {

/// Reads the settings from the environment and the prompt files.
///
/// Required: ANTHROPIC_API_KEY and OPENAI_API_KEY. Optional: CLAUDE_MODEL, OPENAI_MODEL,
/// CLAUDE_WEB_SEARCH_TOOL, CLAUDE_WEB_FETCH_TOOL, VERIFY_STAGE_TIMEOUT_SECONDS (60..86400) and
/// VERIFY_PROMPTS_DIR (default `prompts`, relative to the working directory), which must hold
/// claude_critique.txt and openai.txt. An empty variable counts as unset.
///
/// VERIFY_POLL_WAIT_SECONDS (1..100, default 100): maximum wait in `get_review`.
///
/// What a Claude request asks for, all unset by default, which leaves the request as it always was:
/// CLAUDE_EFFORT (low, medium, high, xhigh or max; default max), CLAUDE_SEARCH_MAX_USES and
/// CLAUDE_FETCH_MAX_USES (1..1000, `max_uses` of the tool; no cap when unset) and
/// CLAUDE_STAGE_TOKEN_BUDGET (1000..1000000000 tokens for one stage; no budget when unset).
///
/// OPENAI_LUNA_MODEL (default gpt-6.2-sol) names the synthesis model.
///
/// What the log file prices a request at, in US dollars: CLAUDE_INPUT_USD_PER_MTOK,
/// CLAUDE_OUTPUT_USD_PER_MTOK, CLAUDE_SEARCH_USD_PER_1000 (default 10) and
/// OPENAI_INPUT_USD_PER_MTOK, OPENAI_OUTPUT_USD_PER_MTOK (Astra), and
/// LUNA_INPUT_USD_PER_MTOK, LUNA_OUTPUT_USD_PER_MTOK. Set prices in pairs. Left out, they are the
/// list prices of the default model, and nothing at all for any other model: the log then has no
/// cost for that provider.
///
/// @throws std::runtime_error naming the first setting that is missing or invalid.
[[nodiscard]] models::Config load_config();

}  // namespace verify::services
