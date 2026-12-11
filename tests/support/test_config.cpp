#include "support/test_config.hpp"

namespace verify::test_support {

models::Config make_config() {
    return {
        .anthropic_key = "test-anthropic-key",
        .openai_key = "test-openai-key",
        .deepseek_key = "test-deepseek-key",
        .gemini_key = "test-gemini-key",
        .claude_model = "claude-fable-5-2",
        .deepseek_model = "deepseek-v4-pro",
        .gemini_model = "gemini-3.5-flash-lite",
        .luna_model = "gpt-6.2-astra",
        .search_tool = "web_search_20260318",
        .fetch_tool = "web_fetch_20260318",
        .critique_prompt = "CRITIQUE PROMPT",
        .deepseek_prompt = "DEEPSEEK PROMPT",
        .gemini_prompt = "GEMINI PROMPT",
        .luna_prompt = "LUNA PROMPT",
        .stage_timeout = std::chrono::seconds(1800),
        .log_file = {},  // no file: a test that wants the log names a file of its own
    };
}

}  // namespace verify::test_support
