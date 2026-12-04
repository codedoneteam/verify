#include "support/test_config.hpp"

namespace verify::test_support {

models::Config make_config() {
    return {
        .anthropic_key = "test-anthropic-key",
        .openai_key = "test-openai-key",
        .claude_model = "claude-fable-5-2",
        .openai_model = "gpt-6.2-astra",
        .search_tool = "web_search_20260318",
        .fetch_tool = "web_fetch_20260318",
        .research_prompt = "RESEARCH PROMPT",
        .critique_prompt = "CRITIQUE PROMPT",
        .astra_prompt = "ASTRA PROMPT",
        .stage_timeout = std::chrono::seconds(1800),
    };
}

}  // namespace verify::test_support
