#include "services/config_loader.hpp"

#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "text/blank.hpp"

namespace verify::services {
namespace {

constexpr std::string_view kDefaultClaudeModel = "claude-fable-5-2";
constexpr std::string_view kDefaultOpenAiModel = "gpt-6.2-astra";
constexpr std::string_view kDefaultSearchTool = "web_search_20260318";
constexpr std::string_view kDefaultFetchTool = "web_fetch_20260318";
constexpr std::string_view kDefaultPromptsDirectory = "prompts";
constexpr std::size_t kMaxPromptBytes = 100000;

/// The value of an environment variable; an empty one counts as unset.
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
        parsed = 0;  // not a number, or too large for a long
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

}  // namespace

models::Config load_config() {
    const std::filesystem::path prompts =
        environment_or("VERIFY_PROMPTS_DIR", kDefaultPromptsDirectory);
    models::Config config;
    config.anthropic_key = required_environment("ANTHROPIC_API_KEY");
    config.openai_key = required_environment("OPENAI_API_KEY");
    config.claude_model = environment_or("CLAUDE_MODEL", kDefaultClaudeModel);
    config.openai_model = environment_or("OPENAI_MODEL", kDefaultOpenAiModel);
    config.search_tool = environment_or("CLAUDE_WEB_SEARCH_TOOL", kDefaultSearchTool);
    config.fetch_tool = environment_or("CLAUDE_WEB_FETCH_TOOL", kDefaultFetchTool);
    config.research_prompt = read_prompt(prompts / "fable_research.txt");
    config.critique_prompt = read_prompt(prompts / "fable_critique.txt");
    config.astra_prompt = read_prompt(prompts / "astra.txt");
    config.stage_timeout = read_stage_timeout();
    return config;
}

}  // namespace verify::services
