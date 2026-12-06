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

/// Writes the two prompt files with distinct contents.
void write_prompts(const TempDir& directory) {
    directory.write("claude_critique.txt", "CRITIQUE");
    directory.write("openai.txt", "OPENAI");
    directory.write("luna.txt", "LUNA");
}

TEST_CASE("load_config: reads the keys and the prompts and defaults everything else") {
    const TempDir prompts;
    write_prompts(prompts);
    const LoaderEnvironment environment(prompts.path());

    const Config config = load_config();

    expect_eq(config.anthropic_key, "fake-anthropic-key", "anthropic key");
    expect_eq(config.openai_key, "fake-openai-key", "openai key");
    expect_eq(config.critique_prompt, "CRITIQUE", "critique prompt");
    expect_eq(config.openai_prompt, "OPENAI", "openai prompt");
    expect_eq(config.luna_prompt, "LUNA", "synthesis prompt");
    expect_eq(config.luna_model, "gpt-6.2-sol", "Sol model");
    expect_eq(config.claude_model, "claude-fable-5-2", "claude model");
    expect_eq(config.openai_model, "gpt-6.2-astra", "openai model");
    expect_eq(config.search_tool, "web_search_20260318", "search tool");
    expect_eq(config.fetch_tool, "web_fetch_20260318", "fetch tool");
    expect_eq(config.stage_timeout, std::chrono::seconds(1800), "stage timeout");
    expect_eq(config.log_file.string(), "verify.log", "log file");
}

/// A price in millionths of a dollar, so that tests compare whole numbers, not doubles.
long long micro_dollars(double dollars) {
    return std::llround(dollars * 1e6);
}

TEST_CASE("load_config: leaves the request as it always was until a variable says otherwise") {
    const TempDir prompts;
    write_prompts(prompts);
    const LoaderEnvironment environment(prompts.path());

    const Config config = load_config();

    expect_eq(config.claude_effort, "low", "effort");
    expect(!config.search_max_uses.has_value(), "no cap on the searches");
    expect(!config.fetch_max_uses.has_value(), "no cap on the fetches");
    expect(!config.stage_token_budget.has_value(), "no token budget");
}

TEST_CASE("load_config: prices all three default models at their requested tiers") {
    const TempDir prompts;
    write_prompts(prompts);
    const LoaderEnvironment environment(prompts.path());

    const Config config = load_config();

    expect(config.rates.claude.has_value(), "Claude is priced");
    expect(config.rates.openai.has_value(), "OpenAI is priced");
    expect(config.rates.luna.has_value(), "Sol is priced");
    expect_eq(micro_dollars(config.rates.luna->input_per_million_tokens), 2'000'000, "Sol in");
    expect_eq(micro_dollars(config.rates.luna->output_per_million_tokens), 10'000'000, "Sol out");
    expect_eq(
        micro_dollars(config.rates.claude->input_per_million_tokens), 16'000'000, "Claude in");
    expect_eq(
        micro_dollars(config.rates.claude->output_per_million_tokens), 80'000'000, "Claude out");
    expect_eq(
        micro_dollars(config.rates.claude->per_thousand_searches), 10'000'000, "Claude searches");
    expect_eq(
        micro_dollars(config.rates.openai->input_per_million_tokens), 16'000'000, "OpenAI in");
    expect_eq(
        micro_dollars(config.rates.openai->output_per_million_tokens), 80'000'000, "OpenAI out");
    expect_eq(micro_dollars(config.rates.openai->per_thousand_searches), 0, "OpenAI searches");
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
    environment.set("VERIFY_LOG_FILE", "/var/log/verify/other.log");

    const Config config = load_config();

    expect_eq(config.claude_model, "model-one", "claude model");
    expect_eq(config.openai_model, "model-two", "openai model");
    expect_eq(config.search_tool, "search-three", "search tool");
    expect_eq(config.fetch_tool, "fetch-four", "fetch tool");
    expect_eq(config.stage_timeout, std::chrono::seconds(120), "stage timeout");
    expect_eq(config.log_file.string(), "/var/log/verify/other.log", "log file");
}

TEST_CASE("load_config: counts an empty variable as unset") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("CLAUDE_MODEL", "");
    environment.set("VERIFY_STAGE_TIMEOUT_SECONDS", "");
    environment.set("VERIFY_LOG_FILE", "");

    const Config config = load_config();

    expect_eq(config.claude_model, "claude-fable-5-2", "claude model");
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
    const char* const names[] = {"claude_critique.txt", "openai.txt", "luna.txt"};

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

TEST_CASE("load_config: looks for the critique prompt first") {
    const TempDir empty;
    const LoaderEnvironment environment(empty.path());

    expect_throws<std::runtime_error>(
        [] { static_cast<void>(load_config()); },
        (empty.path() / "claude_critique.txt").string(),
        "nothing exists");
}

TEST_CASE("load_config: does not read the prompts of the stages that no longer exist") {
    const TempDir prompts;
    write_prompts(prompts);
    prompts.write("fable_research.txt", "");
    prompts.write("fable_critique.txt", "OLD CRITIQUE");
    prompts.write("astra.txt", "OLD ASTRA");
    const LoaderEnvironment environment(prompts.path());

    const Config config = load_config();

    expect_eq(config.critique_prompt, "CRITIQUE", "critique prompt");
    expect_eq(config.openai_prompt, "OPENAI", "openai prompt");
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
        prompts.write("openai.txt", test.content);
        const LoaderEnvironment environment(prompts.path());

        expect_throws<std::runtime_error>(
            [] { static_cast<void>(load_config()); }, "Invalid prompt file", test.label);
    }
}

TEST_CASE("load_config: accepts a prompt of exactly 100000 bytes") {
    const TempDir prompts;
    write_prompts(prompts);
    prompts.write("openai.txt", std::string(100000, 'p'));
    const LoaderEnvironment environment(prompts.path());

    const Config config = load_config();

    expect_eq(config.openai_prompt.size(), 100000U, "prompt size");
}

TEST_CASE("load_config: reads the prompts from ./prompts when no directory is given") {
    const TempDir workdir;
    std::filesystem::create_directories(workdir.path() / "prompts");
    workdir.write("prompts/claude_critique.txt", "C-relative");
    workdir.write("prompts/openai.txt", "O-relative");
    workdir.write("prompts/luna.txt", "L-relative");
    LoaderEnvironment environment(workdir.path());
    environment.set("VERIFY_PROMPTS_DIR", std::nullopt);
    const ScopedCurrentPath in_workdir(workdir.path());

    const Config config = load_config();

    expect_eq(config.critique_prompt, "C-relative", "critique prompt");
    expect_eq(config.openai_prompt, "O-relative", "openai prompt");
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

TEST_CASE(
    "load_config: takes the effort, the tool caps and the token budget from their variables") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("CLAUDE_EFFORT", "xhigh");
    environment.set("CLAUDE_SEARCH_MAX_USES", "10");
    environment.set("CLAUDE_FETCH_MAX_USES", "5");
    environment.set("CLAUDE_STAGE_TOKEN_BUDGET", "200000");

    const Config config = load_config();

    expect_eq(config.claude_effort, "xhigh", "effort");
    expect_eq(config.search_max_uses, std::optional<std::uint64_t>(10), "search cap");
    expect_eq(config.fetch_max_uses, std::optional<std::uint64_t>(5), "fetch cap");
    expect_eq(config.stage_token_budget, std::optional<std::uint64_t>(200000), "token budget");
}

TEST_CASE("load_config: counts an empty effort, cap or budget as unset") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("CLAUDE_EFFORT", "");
    environment.set("CLAUDE_SEARCH_MAX_USES", "");
    environment.set("CLAUDE_FETCH_MAX_USES", "");
    environment.set("CLAUDE_STAGE_TOKEN_BUDGET", "");

    const Config config = load_config();

    expect_eq(config.claude_effort, "low", "effort");
    expect(!config.search_max_uses.has_value(), "search cap");
    expect(!config.fetch_max_uses.has_value(), "fetch cap");
    expect(!config.stage_token_budget.has_value(), "token budget");
}

TEST_CASE("load_config: accepts each effort the API knows and no other") {
    const TempDir prompts;
    write_prompts(prompts);
    for (const char* effort : {"low", "medium", "high", "xhigh", "max"}) {
        LoaderEnvironment environment(prompts.path());
        environment.set("CLAUDE_EFFORT", effort);

        expect_eq(load_config().claude_effort, effort, effort);
    }

    for (const char* effort : {"ultra", "MAX", "Max", "x-high", " max", "max ", "none", "1"}) {
        LoaderEnvironment environment(prompts.path());
        environment.set("CLAUDE_EFFORT", effort);

        expect_throws<std::runtime_error>(
            [] { static_cast<void>(load_config()); },
            "CLAUDE_EFFORT must be one of low, medium, high, xhigh, max",
            effort);
    }
}

TEST_CASE("load_config: accepts a tool cap from 1 to 1000 uses") {
    struct Case {
        const char* text;
        std::uint64_t uses;
    };
    const Case cases[] = {{"1", 1}, {"2", 2}, {"10", 10}, {"999", 999}, {"1000", 1000}};
    const TempDir prompts;
    write_prompts(prompts);

    for (const Case& test : cases) {
        LoaderEnvironment environment(prompts.path());
        environment.set("CLAUDE_SEARCH_MAX_USES", test.text);
        environment.set("CLAUDE_FETCH_MAX_USES", test.text);

        const Config config = load_config();

        expect_eq(config.search_max_uses, std::optional<std::uint64_t>(test.uses), test.text);
        expect_eq(config.fetch_max_uses, std::optional<std::uint64_t>(test.uses), test.text);
    }
}

TEST_CASE("load_config: rejects a tool cap outside the range or not a plain number") {
    const char* const texts[] = {
        "0",
        "1001",
        "-1",
        "+5",
        "abc",
        "5 ",
        " 5",
        "5.0",
        "1e2",
        "0x10",
        "99999999999999999999",
        "٥",
    };
    const TempDir prompts;
    write_prompts(prompts);

    for (const char* name : {"CLAUDE_SEARCH_MAX_USES", "CLAUDE_FETCH_MAX_USES"}) {
        for (const char* text : texts) {
            LoaderEnvironment environment(prompts.path());
            environment.set(name, text);

            expect_throws<std::runtime_error>(
                [] { static_cast<void>(load_config()); },
                std::string(name) + " must be 1..1000",
                std::string(name) + "=" + text);
        }
    }
}

TEST_CASE("load_config: accepts a token budget from 1000 to 1000000000") {
    struct Case {
        const char* text;
        std::uint64_t tokens;
    };
    const Case cases[] = {
        {"1000", 1000},
        {"1001", 1001},
        {"200000", 200000},
        {"999999999", 999'999'999},
        {"1000000000", 1'000'000'000},
    };
    const TempDir prompts;
    write_prompts(prompts);

    for (const Case& test : cases) {
        LoaderEnvironment environment(prompts.path());
        environment.set("CLAUDE_STAGE_TOKEN_BUDGET", test.text);

        expect_eq(
            load_config().stage_token_budget, std::optional<std::uint64_t>(test.tokens), test.text);
    }
}

TEST_CASE("load_config: rejects a token budget outside the range or not a plain number") {
    const char* const texts[] = {
        "999", "0", "1000000001", "-1000", "200k", "2e5", "200 000", "200000.0", "٢٠٠٠٠٠"};
    const TempDir prompts;
    write_prompts(prompts);

    for (const char* text : texts) {
        LoaderEnvironment environment(prompts.path());
        environment.set("CLAUDE_STAGE_TOKEN_BUDGET", text);

        expect_throws<std::runtime_error>(
            [] { static_cast<void>(load_config()); },
            "CLAUDE_STAGE_TOKEN_BUDGET must be 1000..1000000000",
            text);
    }
}

TEST_CASE("load_config: takes the prices of a model from their variables") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("CLAUDE_MODEL", "claude-haiku-5-5");
    environment.set("OPENAI_MODEL", "gpt-6-luna");
    environment.set("CLAUDE_INPUT_USD_PER_MTOK", "0.10");
    environment.set("CLAUDE_OUTPUT_USD_PER_MTOK", "0.50");
    environment.set("OPENAI_INPUT_USD_PER_MTOK", "0.1");
    environment.set("OPENAI_OUTPUT_USD_PER_MTOK", "0.5");

    const Config config = load_config();

    expect(config.rates.claude.has_value() && config.rates.openai.has_value(), "both priced");
    expect_eq(micro_dollars(config.rates.claude->input_per_million_tokens), 100'000, "Claude in");
    expect_eq(micro_dollars(config.rates.claude->output_per_million_tokens), 500'000, "Claude out");
    expect_eq(micro_dollars(config.rates.openai->input_per_million_tokens), 100'000, "OpenAI in");
    expect_eq(micro_dollars(config.rates.openai->output_per_million_tokens), 500'000, "OpenAI out");
}

TEST_CASE(
    "load_config: charges Claude's searches at ten dollars a thousand unless told otherwise") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("CLAUDE_MODEL", "claude-haiku-5-5");
    environment.set("CLAUDE_INPUT_USD_PER_MTOK", "0.10");
    environment.set("CLAUDE_OUTPUT_USD_PER_MTOK", "0.50");

    expect_eq(
        micro_dollars(load_config().rates.claude->per_thousand_searches),
        10'000'000,
        "the default fee");

    environment.set("CLAUDE_SEARCH_USD_PER_1000", "7.5");

    expect_eq(
        micro_dollars(load_config().rates.claude->per_thousand_searches),
        7'500'000,
        "the fee that was given");
}

TEST_CASE("load_config: lets the search fee change that of the default model too") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("CLAUDE_SEARCH_USD_PER_1000", "0");

    const Config config = load_config();

    expect_eq(micro_dollars(config.rates.claude->input_per_million_tokens), 16'000'000, "input");
    expect_eq(micro_dollars(config.rates.claude->per_thousand_searches), 0, "searches");
}

TEST_CASE("load_config: does not guess the price of a model that is not the default") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("CLAUDE_MODEL", "claude-haiku-5-5");
    environment.set("OPENAI_MODEL", "gpt-6-luna");

    const Config config = load_config();

    expect(!config.rates.claude.has_value(), "no prices for Claude's other model");
    expect(!config.rates.openai.has_value(), "no prices for OpenAI's other model");
}

TEST_CASE("load_config: prices one provider without the other") {
    const TempDir prompts;
    write_prompts(prompts);
    LoaderEnvironment environment(prompts.path());
    environment.set("CLAUDE_MODEL", "claude-haiku-5-5");

    const Config config = load_config();

    expect(!config.rates.claude.has_value(), "Claude's other model has no prices");
    expect(config.rates.openai.has_value(), "OpenAI's default model has its list prices");
}

TEST_CASE("load_config: wants the two token prices of a provider together") {
    struct Case {
        const char* variable;
        const char* message;
    };
    const Case cases[] = {
        {"CLAUDE_INPUT_USD_PER_MTOK",
         "CLAUDE_INPUT_USD_PER_MTOK and CLAUDE_OUTPUT_USD_PER_MTOK must be given together"},
        {"CLAUDE_OUTPUT_USD_PER_MTOK",
         "CLAUDE_INPUT_USD_PER_MTOK and CLAUDE_OUTPUT_USD_PER_MTOK must be given together"},
        {"OPENAI_INPUT_USD_PER_MTOK",
         "OPENAI_INPUT_USD_PER_MTOK and OPENAI_OUTPUT_USD_PER_MTOK must be given together"},
        {"OPENAI_OUTPUT_USD_PER_MTOK",
         "OPENAI_INPUT_USD_PER_MTOK and OPENAI_OUTPUT_USD_PER_MTOK must be given together"},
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
        environment.set("CLAUDE_INPUT_USD_PER_MTOK", test.text);
        environment.set("CLAUDE_OUTPUT_USD_PER_MTOK", "1");

        expect_eq(
            micro_dollars(load_config().rates.claude->input_per_million_tokens),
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
         {"CLAUDE_INPUT_USD_PER_MTOK",
          "CLAUDE_OUTPUT_USD_PER_MTOK",
          "CLAUDE_SEARCH_USD_PER_1000",
          "OPENAI_INPUT_USD_PER_MTOK",
          "OPENAI_OUTPUT_USD_PER_MTOK"}) {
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
