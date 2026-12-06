#include "support/loader_environment.hpp"

#include <array>
#include <string_view>
#include <utility>

namespace verify::test_support {
namespace {

constexpr std::array<std::string_view, 19> kOptionalVariables = {
    "CLAUDE_MODEL",
    "OPENAI_MODEL",
    "OPENAI_LUNA_MODEL",
    "LUNA_INPUT_USD_PER_MTOK",
    "LUNA_OUTPUT_USD_PER_MTOK",
    "CLAUDE_WEB_SEARCH_TOOL",
    "CLAUDE_WEB_FETCH_TOOL",
    "VERIFY_STAGE_TIMEOUT_SECONDS",
    "VERIFY_LOG_FILE",
    "VERIFY_POLL_WAIT_SECONDS",
    "CLAUDE_EFFORT",
    "CLAUDE_SEARCH_MAX_USES",
    "CLAUDE_FETCH_MAX_USES",
    "CLAUDE_STAGE_TOKEN_BUDGET",
    "CLAUDE_INPUT_USD_PER_MTOK",
    "CLAUDE_OUTPUT_USD_PER_MTOK",
    "CLAUDE_SEARCH_USD_PER_1000",
    "OPENAI_INPUT_USD_PER_MTOK",
    "OPENAI_OUTPUT_USD_PER_MTOK",
};

}  // namespace

LoaderEnvironment::LoaderEnvironment(const std::filesystem::path& prompts_directory) {
    set("ANTHROPIC_API_KEY", "fake-anthropic-key");
    set("OPENAI_API_KEY", "fake-openai-key");
    set("VERIFY_PROMPTS_DIR", prompts_directory.string());
    for (const std::string_view name : kOptionalVariables) {
        set(std::string(name), std::nullopt);
    }
}

LoaderEnvironment::~LoaderEnvironment() {
    // Undo in reverse order, so that a variable that was set twice returns to its first value.
    while (!scoped_.empty()) {
        scoped_.pop_back();
    }
}

void LoaderEnvironment::set(const std::string& name, std::optional<std::string> value) {
    scoped_.push_back(std::make_unique<ScopedEnv>(name, std::move(value)));
}

}  // namespace verify::test_support
