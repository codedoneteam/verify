#include "services/read_usage.hpp"

#include <cstdint>

#include "models/usage.hpp"
#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::models::Provider;
using verify::models::Usage;
using verify::services::read_usage;
using verify::test_support::parse;

TEST_CASE("read_usage: reads the tokens and the web searches Claude reports") {
    const Usage usage = read_usage(
        parse(
            R"({"input_tokens":1200,"output_tokens":3400,"server_tool_use":{"web_search_requests":3,"web_fetch_requests":9}})"),
        Provider::Claude);

    expect_eq(usage.input_tokens, std::uint64_t{1200}, "input tokens");
    expect_eq(usage.output_tokens, std::uint64_t{3400}, "output tokens");
    expect_eq(usage.web_searches, std::uint64_t{3}, "web searches, not fetches");
}

TEST_CASE("read_usage: reads the usage of OpenAI, which has no tool counters") {
    const Usage usage = read_usage(
        parse(
            R"({"input_tokens":50,"output_tokens":7,"output_tokens_details":{"reasoning_tokens":4}})"),
        Provider::OpenAI);

    expect_eq(usage.input_tokens, std::uint64_t{50}, "input tokens");
    expect_eq(usage.output_tokens, std::uint64_t{7}, "output tokens, reasoning included");
    expect_eq(usage.web_searches, std::uint64_t{0}, "web searches");
}

TEST_CASE("read_usage: counts what is missing or not a count as zero") {
    const char* const texts[] = {
        "{}",
        "null",
        "[]",
        "7",
        R"("text")",
        R"({"input_tokens":"12","output_tokens":-5,"server_tool_use":{"web_search_requests":null}})",
        R"({"input_tokens":1.5,"output_tokens":true,"server_tool_use":7})",
    };

    for (const char* text : texts) {
        expect_eq(read_usage(parse(text), Provider::Claude).empty(), true, text);
    }
}

}  // namespace
