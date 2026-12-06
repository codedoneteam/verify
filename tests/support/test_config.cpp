#include "support/test_config.hpp"

namespace verify::test_support {

models::Config make_config() {
    return {
        .anthropic_key = "test-anthropic-key",
        .openai_key = "test-openai-key",
        .claude_model = "claude-fable-5-2",
        .openai_model = "gpt-6.2-astra",
        .luna_model = "gpt-6.2-sol",
        .search_tool = "web_search_20260318",
        .fetch_tool = "web_fetch_20260318",
        .critique_prompt = "CRITIQUE PROMPT",
        .openai_prompt = "OPENAI PROMPT",
        .luna_prompt = "LUNA PROMPT",
        .stage_timeout = std::chrono::seconds(1800),
        .log_file = {},  // no file: a test that wants the log names a file of its own
    };
}

}  // namespace verify::test_support
