#include "models/usage.hpp"

#include <cstdint>

#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::models::Usage;

TEST_CASE("Usage: tokens adds the input to the output and leaves the searches out") {
    const Usage usage{.input_tokens = 100, .output_tokens = 20, .web_searches = 3};

    expect_eq(usage.tokens(), std::uint64_t{120}, "tokens");
}

TEST_CASE("Usage: is empty only when nothing was counted") {
    struct Case {
        const char* label;
        Usage usage;
        bool empty;
    };
    const Case cases[] = {
        {"nothing", {}, true},
        {"one input token", {.input_tokens = 1}, false},
        {"one output token", {.output_tokens = 1}, false},
        {"one search", {.web_searches = 1}, false},
    };

    for (const Case& test : cases) {
        expect_eq(test.usage.empty(), test.empty, test.label);
    }
}

TEST_CASE("Usage: += adds every counter") {
    Usage total{.input_tokens = 1, .output_tokens = 2, .web_searches = 3};

    total += Usage{.input_tokens = 10, .output_tokens = 20, .web_searches = 30};

    expect_eq(total.input_tokens, std::uint64_t{11}, "input tokens");
    expect_eq(total.output_tokens, std::uint64_t{22}, "output tokens");
    expect_eq(total.web_searches, std::uint64_t{33}, "web searches");
}

}  // namespace
