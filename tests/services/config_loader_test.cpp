#include "services/config_loader.hpp"

#include <chrono>
#include <stdexcept>
#include <string>

#include "models/config.hpp"
#include "support/loader_environment.hpp"
#include "support/scoped_current_path.hpp"
#include "support/temp_dir.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using mini_test::expect_throws;
using verify::models::Config;
using verify::services::load_config;
using verify::test_support::LoaderEnvironment;
using verify::test_support::ScopedCurrentPath;
using verify::test_support::TempDir;

/// Writes the three prompt files with distinct contents.
void write_prompts(const TempDir& directory) {
    directory.write("fable_research.txt", "RESEARCH");
    directory.write("fable_critique.txt", "CRITIQUE");
    directory.write("astra.txt", "ASTRA");
}

TEST_CASE("load_config: reads the keys and the prompts and defaults everything else") {
    const TempDir prompts;
    write_prompts(prompts);
    const LoaderEnvironment environment(prompts.path());

    const Config config = load_config();

    expect_eq(config.anthropic_key, "fake-anthropic-key", "anthropic key");
    expect_eq(config.openai_key, "fake-openai-key", "openai key");
    expect_eq(config.research_prompt, "RESEARCH", "research prompt");
    expect_eq(config.critique_prompt, "CRITIQUE", "critique prompt");
    expect_eq(config.astra_prompt, "ASTRA", "astra prompt");
    expect_eq(config.claude_model, "claude-fable-5-2", "claude model");
    expect_eq(config.openai_model, "gpt-6.2-astra", "openai model");
    expect_eq(config.search_tool, "web_search_20260318", "search tool");
    expect_eq(config.fetch_tool, "web_fetch_20260318", "fetch tool");
    expect_eq(config.stage_timeout, std::chrono::seconds(1800), "stage timeout");
}

TEST_CASE("load_config: takes every optional setting from its variable") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("CLAUDE_MODEL", "model-one");
    environment.set("OPENAI_MODEL", "model-two");
    environment.set("CLAUDE_WEB_SEARCH_TOOL", "search-three");
    environment.set("CLAUDE_WEB_FETCH_TOOL", "fetch-four");
    environment.set("VERIFY_STAGE_TIMEOUT_SECONDS", "120");

    const Config config = load_config();

    expect_eq(config.claude_model, "model-one", "claude model");
    expect_eq(config.openai_model, "model-two", "openai model");
    expect_eq(config.search_tool, "search-three", "search tool");
    expect_eq(config.fetch_tool, "fetch-four", "fetch tool");
    expect_eq(config.stage_timeout, std::chrono::seconds(120), "stage timeout");
}

TEST_CASE("load_config: counts an empty variable as unset") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("CLAUDE_MODEL", "");
    environment.set("VERIFY_STAGE_TIMEOUT_SECONDS", "");

    const Config config = load_config();

    expect_eq(config.claude_model, "claude-fable-5-2", "claude model");
    expect_eq(config.stage_timeout, std::chrono::seconds(1800), "stage timeout");
}

TEST_CASE("load_config: names the API key that is missing or empty") {
    struct Case {
        const char* label;
        const char* variable;
        const char* value;  // nullptr removes the variable
    };
    const Case cases[] = {
        {"anthropic unset", "ANTHROPIC_API_KEY", nullptr},
        {"anthropic empty", "ANTHROPIC_API_KEY", ""},
        {"openai unset", "OPENAI_API_KEY", nullptr},
        {"openai empty", "OPENAI_API_KEY", ""},
    };
    const TempDir prompts;
    write_prompts(prompts);

    for (const Case& test : cases) {
        LoaderEnvironment environment(prompts.path());
        environment.set(
            test.variable,
            test.value == nullptr ? std::nullopt : std::optional<std::string>(test.value));

        expect_throws<std::runtime_error>(
            [] { static_cast<void>(load_config()); },
            std::string("Missing environment: ") + test.variable,
            test.label);
    }
}

TEST_CASE("load_config: reports the Anthropic key before the OpenAI key") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("ANTHROPIC_API_KEY", std::nullopt);
    environment.set("OPENAI_API_KEY", std::nullopt);

    expect_throws<std::runtime_error>(
        [] { static_cast<void>(load_config()); },
        "Missing environment: ANTHROPIC_API_KEY",
        "both missing");
}

TEST_CASE("load_config: names the prompt file that is missing") {
    const char* const names[] = {"fable_research.txt", "fable_critique.txt", "astra.txt"};

    for (const char* missing : names) {
        const TempDir prompts;
        write_prompts(prompts);
        std::filesystem::remove(prompts.path() / missing);
        const LoaderEnvironment environment(prompts.path());

        expect_throws<std::runtime_error>(
            [] { static_cast<void>(load_config()); },
            "Missing prompt file: " + (prompts.path() / missing).string(),
            missing);
    }
}

TEST_CASE("load_config: looks for the research prompt first") {
    const TempDir empty;
    const LoaderEnvironment environment(empty.path());

    expect_throws<std::runtime_error>(
        [] { static_cast<void>(load_config()); },
        (empty.path() / "fable_research.txt").string(),
        "nothing exists");
}

TEST_CASE("load_config: rejects a prompt that is blank or over 100000 bytes") {
    struct Case {
        const char* label;
        std::string content;
    };
    const Case cases[] = {
        {"empty", ""},
        {"blank", " \t\r\n"},
        {"100001 bytes", std::string(100001, 'p')},
    };

    for (const Case& test : cases) {
        const TempDir prompts;
        write_prompts(prompts);
        prompts.write("astra.txt", test.content);
        const LoaderEnvironment environment(prompts.path());

        expect_throws<std::runtime_error>(
            [] { static_cast<void>(load_config()); }, "Invalid prompt file", test.label);
    }
}

TEST_CASE("load_config: accepts a prompt of exactly 100000 bytes") {
    const TempDir prompts;
    write_prompts(prompts);
    prompts.write("astra.txt", std::string(100000, 'p'));
    const LoaderEnvironment environment(prompts.path());

    const Config config = load_config();

    expect_eq(config.astra_prompt.size(), 100000U, "prompt size");
}

TEST_CASE("load_config: reads the prompts from ./prompts when no directory is given") {
    const TempDir workdir;
    std::filesystem::create_directories(workdir.path() / "prompts");
    workdir.write("prompts/fable_research.txt", "R-relative");
    workdir.write("prompts/fable_critique.txt", "C-relative");
    workdir.write("prompts/astra.txt", "A-relative");
    LoaderEnvironment environment(workdir.path());
    environment.set("VERIFY_PROMPTS_DIR", std::nullopt);
    const ScopedCurrentPath in_workdir(workdir.path());

    const Config config = load_config();

    expect_eq(config.research_prompt, "R-relative", "research prompt");
    expect_eq(config.astra_prompt, "A-relative", "astra prompt");
}

TEST_CASE("load_config: accepts a stage timeout from 60 to 86400 seconds") {
    struct Case {
        const char* text;
        int seconds;
    };
    const Case cases[] = {
        {"60", 60}, {"61", 61}, {"1800", 1800}, {"86399", 86399}, {"86400", 86400}};
    const TempDir prompts;
    write_prompts(prompts);

    for (const Case& test : cases) {
        LoaderEnvironment environment(prompts.path());
        environment.set("VERIFY_STAGE_TIMEOUT_SECONDS", test.text);

        expect_eq(load_config().stage_timeout, std::chrono::seconds(test.seconds), test.text);
    }
}

TEST_CASE("load_config: rejects a stage timeout outside the range or not a plain number") {
    const char* const texts[] = {
        "59",
        "86401",
        "0",
        "-5",
        "abc",
        "60s",
        "60.5",
        "1e3",
        "60 ",
        "99999999999999999999",
        "٦٠",
    };
    const TempDir prompts;
    write_prompts(prompts);

    for (const char* text : texts) {
        LoaderEnvironment environment(prompts.path());
        environment.set("VERIFY_STAGE_TIMEOUT_SECONDS", text);

        expect_throws<std::runtime_error>(
            [] { static_cast<void>(load_config()); },
            "VERIFY_STAGE_TIMEOUT_SECONDS must be 60..86400",
            text);
    }
}

}  // namespace
