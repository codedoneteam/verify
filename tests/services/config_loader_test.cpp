#include "services/config_loader.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

#include "models/config.hpp"
#include "support/loader_environment.hpp"
#include "support/scoped_current_path.hpp"
#include "support/temp_dir.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using mini_test::expect_throws;
using verify::models::Config;
using verify::services::load_config;
using verify::test_support::LoaderEnvironment;
using verify::test_support::ScopedCurrentPath;
using verify::test_support::TempDir;

/// Writes the four prompt files with distinct contents.
void write_prompts(const TempDir& directory) {
    directory.write("claude_critique.txt", "CLAUDE");
    directory.write("deepseek_critique.txt", "DEEPSEEK");
    directory.write("gemini_critique.txt", "GEMINI");
    directory.write("complete.txt", "LUNA");
}

TEST_CASE("load_config: reads the keys and the prompts and defaults everything else") {
    const TempDir prompts;
    write_prompts(prompts);
    const LoaderEnvironment environment(prompts.path());

    const Config config = load_config();

    expect_eq(config.anthropic_key, "fake-anthropic-key", "Anthropic key");
    expect_eq(config.claude_model, "claude-fable-5-2", "Claude model");
    expect_eq(config.claude_effort, "low", "Claude effort");
    expect_eq(config.critique_prompt, "CLAUDE", "Claude prompt");
    expect_eq(config.openai_key, "fake-openai-key", "openai key");
    expect_eq(config.gemini_key, "fake-gemini-key", "Gemini key");
    expect_eq(config.gemini_prompt, "GEMINI", "Gemini prompt");
    expect_eq(config.gemini_model, "gemini-3.5-flash-lite", "Gemini model");
    expect_eq(config.deepseek_key, "fake-deepseek-key", "DeepSeek key");
    expect_eq(config.deepseek_prompt, "DEEPSEEK", "DeepSeek prompt");
    expect_eq(config.luna_prompt, "LUNA", "synthesis prompt");
    expect_eq(config.luna_model, "gpt-6.2-astra", "synthesis model");
    expect_eq(config.deepseek_model, "deepseek-v4-pro", "DeepSeek model");
    expect_eq(config.stage_timeout, std::chrono::seconds(1800), "stage timeout");
    expect_eq(config.log_file.string(), "verify.log", "log file");
}

/// A price in millionths of a dollar, so that tests compare whole numbers, not doubles.
long long micro_dollars(double dollars) {
    return std::llround(dollars * 1e6);
}

TEST_CASE("load_config: prices the synthesis model at its requested tier") {
    const TempDir prompts;
    write_prompts(prompts);
    const LoaderEnvironment environment(prompts.path());

    const Config config = load_config();

    expect(
        !config.rates.of(verify::models::Provider::DeepSeek).has_value(), "DeepSeek is not priced");
    expect(config.rates.luna.has_value(), "synthesis is priced");
    expect_eq(
        micro_dollars(config.rates.luna->input_per_million_tokens), 8'000'000, "synthesis in");
    expect_eq(
        micro_dollars(config.rates.luna->output_per_million_tokens), 40'000'000, "synthesis out");
}

TEST_CASE("load_config: takes every optional setting from its variable") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("DEEPSEEK_MODEL", "model-two");
    environment.set("GEMINI_MODEL", "gemini-custom");
    environment.set("VERIFY_STAGE_TIMEOUT_SECONDS", "120");
    environment.set("VERIFY_LOG_FILE", "/var/log/verify/other.log");

    const Config config = load_config();

    expect_eq(config.deepseek_model, "model-two", "DeepSeek model");
    expect_eq(config.gemini_model, "gemini-custom", "Gemini model");
    expect_eq(config.stage_timeout, std::chrono::seconds(120), "stage timeout");
    expect_eq(config.log_file.string(), "/var/log/verify/other.log", "log file");
}

TEST_CASE("load_config: rejects a Gemini model that is not a single model name") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("GEMINI_MODEL", "models/gemini-custom?setting=secret");

    expect_throws<std::runtime_error>(
        [] { static_cast<void>(load_config()); }, "GEMINI_MODEL", "model path and query");
}

TEST_CASE("load_config: counts an empty variable as unset") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("VERIFY_STAGE_TIMEOUT_SECONDS", "");
    environment.set("VERIFY_LOG_FILE", "");

    const Config config = load_config();

    expect_eq(config.stage_timeout, std::chrono::seconds(1800), "stage timeout");
    expect_eq(config.log_file.string(), "verify.log", "log file");
}

TEST_CASE("load_config: names the API key that is missing or empty") {
    struct Case {
        const char* label;
        const char* variable;
        const char* value;  // nullptr removes the variable
    };
    const Case cases[] = {
        {"Anthropic unset", "ANTHROPIC_API_KEY", nullptr},
        {"Anthropic empty", "ANTHROPIC_API_KEY", ""},
        {"openai unset", "OPENAI_API_KEY", nullptr},
        {"openai empty", "OPENAI_API_KEY", ""},
        {"DeepSeek unset", "DEEPSEEK_API_KEY", nullptr},
        {"DeepSeek empty", "DEEPSEEK_API_KEY", ""},
        {"Gemini unset", "GEMINI_API_KEY", nullptr},
        {"Gemini empty", "GEMINI_API_KEY", ""},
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

TEST_CASE("load_config: names the prompt file that is missing") {
    const char* const names[] = {
        "claude_critique.txt", "deepseek_critique.txt", "gemini_critique.txt", "complete.txt"};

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

TEST_CASE("load_config: does not read the prompts of the stages that no longer exist") {
    const TempDir prompts;
    write_prompts(prompts);
    prompts.write("fable_research.txt", "");
    prompts.write("fable_critique.txt", "OLD CRITIQUE");
    prompts.write("astra.txt", "OLD ASTRA");
    prompts.write("openai.txt", "");
    const LoaderEnvironment environment(prompts.path());

    const Config config = load_config();

    expect_eq(config.deepseek_prompt, "DEEPSEEK", "DeepSeek prompt");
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
        prompts.write("deepseek_critique.txt", test.content);
        const LoaderEnvironment environment(prompts.path());

        expect_throws<std::runtime_error>(
            [] { static_cast<void>(load_config()); }, "Invalid prompt file", test.label);
    }
}

TEST_CASE("load_config: accepts a prompt of exactly 100000 bytes") {
    const TempDir prompts;
    write_prompts(prompts);
    prompts.write("deepseek_critique.txt", std::string(100000, 'p'));
    const LoaderEnvironment environment(prompts.path());

    const Config config = load_config();

    expect_eq(config.deepseek_prompt.size(), 100000U, "prompt size");
}

TEST_CASE("load_config: reads the prompts from ./prompts when no directory is given") {
    const TempDir workdir;
    std::filesystem::create_directories(workdir.path() / "prompts");
    workdir.write("prompts/claude_critique.txt", "C-relative");
    workdir.write("prompts/deepseek_critique.txt", "D-relative");
    workdir.write("prompts/gemini_critique.txt", "G-relative");
    workdir.write("prompts/complete.txt", "L-relative");
    LoaderEnvironment environment(workdir.path());
    environment.set("VERIFY_PROMPTS_DIR", std::nullopt);
    const ScopedCurrentPath in_workdir(workdir.path());

    const Config config = load_config();

    expect_eq(config.deepseek_prompt, "D-relative", "DeepSeek prompt");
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

TEST_CASE("load_config: holds a poll for 100 seconds unless told otherwise") {
    const TempDir prompts;
    write_prompts(prompts);
    const LoaderEnvironment environment(prompts.path());

    expect_eq(load_config().poll_wait, std::chrono::seconds(100), "poll wait");
}

TEST_CASE("load_config: takes the wait of a call from VERIFY_POLL_WAIT_SECONDS, from 1 to 100") {
    struct Case {
        const char* text;
        int seconds;
    };
    const Case cases[] = {{"1", 1}, {"2", 2}, {"45", 45}, {"99", 99}, {"100", 100}};
    const TempDir prompts;
    write_prompts(prompts);

    for (const Case& test : cases) {
        LoaderEnvironment environment(prompts.path());
        environment.set("VERIFY_POLL_WAIT_SECONDS", test.text);

        expect_eq(load_config().poll_wait, std::chrono::seconds(test.seconds), test.text);
    }
}

TEST_CASE("load_config: rejects a wait of a call outside 1..100 or not a plain number") {
    const char* const texts[] = {"0", "101", "-1", "+5", "abc", "20s", " 20", "20 ", "2.5", "1e1"};
    const TempDir prompts;
    write_prompts(prompts);

    for (const char* text : texts) {
        LoaderEnvironment environment(prompts.path());
        environment.set("VERIFY_POLL_WAIT_SECONDS", text);

        expect_throws<std::runtime_error>(
            [] { static_cast<void>(load_config()); },
            "VERIFY_POLL_WAIT_SECONDS must be 1..100",
            text);
    }
}

TEST_CASE("load_config: counts an empty VERIFY_POLL_WAIT_SECONDS as unset") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("VERIFY_POLL_WAIT_SECONDS", "");

    expect_eq(load_config().poll_wait, std::chrono::seconds(100), "poll wait");
}

TEST_CASE("load_config: takes the prices of a model from their variables") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("OPENAI_LUNA_MODEL", "gpt-6-luna");
    environment.set("LUNA_INPUT_USD_PER_MTOK", "0.1");
    environment.set("LUNA_OUTPUT_USD_PER_MTOK", "0.5");

    const Config config = load_config();

    expect(config.rates.luna.has_value(), "synthesis priced");
    expect_eq(micro_dollars(config.rates.luna->input_per_million_tokens), 100'000, "synthesis in");
    expect_eq(
        micro_dollars(config.rates.luna->output_per_million_tokens), 500'000, "synthesis out");
}

TEST_CASE("load_config: does not guess the price of a model that is not the default") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("OPENAI_LUNA_MODEL", "gpt-6-luna");

    const Config config = load_config();

    expect(!config.rates.luna.has_value(), "no prices for the other synthesis model");
}

TEST_CASE("load_config: wants the two token prices of a provider together") {
    struct Case {
        const char* variable;
        const char* message;
    };
    const Case cases[] = {
        {"LUNA_INPUT_USD_PER_MTOK",
         "LUNA_INPUT_USD_PER_MTOK and LUNA_OUTPUT_USD_PER_MTOK must be given together"},
        {"LUNA_OUTPUT_USD_PER_MTOK",
         "LUNA_INPUT_USD_PER_MTOK and LUNA_OUTPUT_USD_PER_MTOK must be given together"},
    };
    const TempDir prompts;
    write_prompts(prompts);

    for (const Case& test : cases) {
        LoaderEnvironment environment(prompts.path());
        environment.set(test.variable, "1.5");

        expect_throws<std::runtime_error>(
            [] { static_cast<void>(load_config()); }, test.message, test.variable);
    }
}

TEST_CASE("load_config: accepts a price of digits with an optional fraction up to 100000") {
    struct Case {
        const char* text;
        long long micro;
    };
    const Case cases[] = {
        {"0", 0},
        {"8", 8'000'000},
        {"0.10", 100'000},
        {"40.0", 40'000'000},
        {"0.000001", 1},
        {"100000", 100'000'000'000},
        {"100000.0", 100'000'000'000},
    };
    const TempDir prompts;
    write_prompts(prompts);

    for (const Case& test : cases) {
        LoaderEnvironment environment(prompts.path());
        environment.set("LUNA_INPUT_USD_PER_MTOK", test.text);
        environment.set("LUNA_OUTPUT_USD_PER_MTOK", "1");

        expect_eq(
            micro_dollars(load_config().rates.luna->input_per_million_tokens),
            test.micro,
            test.text);
    }
}

TEST_CASE("load_config: rejects a price that is not a plain non-negative decimal number") {
    const char* const texts[] = {
        "-1",
        "+1",
        "abc",
        ".5",
        "5.",
        "1,5",
        "1e3",
        "0x10",
        "nan",
        "inf",
        " 5",
        "5 ",
        "100001",
        "100000.01",
        "1.2.3",
        "٥",
    };
    const TempDir prompts;
    write_prompts(prompts);

    for (const char* name :
         {"LUNA_INPUT_USD_PER_MTOK", "LUNA_OUTPUT_USD_PER_MTOK"}) {
        for (const char* text : texts) {
            LoaderEnvironment environment(prompts.path());
            environment.set(name, text);

            expect_throws<std::runtime_error>(
                [] { static_cast<void>(load_config()); },
                std::string(name) + " must be a price in US dollars, from 0 to 100000",
                std::string(name) + "=" + text);
        }
    }
}

}  // namespace
