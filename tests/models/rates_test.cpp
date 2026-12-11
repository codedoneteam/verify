#include "models/rates.hpp"

#include <cmath>

#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::models::Rates;
using verify::models::Usage;

/// A cost in millionths of a dollar, so that tests compare whole numbers, not doubles.
long long micro_dollars(double dollars) {
    return std::llround(dollars * 1e6);
}

constexpr Rates kListPrices{
    .input_per_million_tokens = 8.0,
    .output_per_million_tokens = 40.0,
    .per_thousand_searches = 10.0,
};

TEST_CASE("Rates: cost_of prices tokens per million and searches per thousand") {
    const Usage usage{.input_tokens = 1'000'000, .output_tokens = 500'000, .web_searches = 25};

    // 8 dollars for the input, 20 for the output and a quarter for the searches.
    expect_eq(micro_dollars(kListPrices.cost_of(usage)), 28'250'000, "cost");
}

TEST_CASE("Rates: cost_of prices each counter on its own") {
    expect_eq(
        micro_dollars(kListPrices.cost_of({.input_tokens = 1'000'000})), 8'000'000, "input only");
    expect_eq(
        micro_dollars(kListPrices.cost_of({.output_tokens = 1'000'000})),
        40'000'000,
        "output only");
    expect_eq(
        micro_dollars(kListPrices.cost_of({.web_searches = 1'000})), 10'000'000, "searches only");
    expect_eq(micro_dollars(kListPrices.cost_of({})), 0, "nothing");
}

TEST_CASE("Rates: cost_of keeps the fractions of cheap rates") {
    const Rates cheap{
        .input_per_million_tokens = 0.10,
        .output_per_million_tokens = 0.50,
        .per_thousand_searches = 10.0,
    };
    const Usage usage{.input_tokens = 1'234'567, .output_tokens = 89'012, .web_searches = 3};

    // 0.1234567 for the input, 0.044506 for the output and 0.03 for the searches.
    expect_eq(micro_dollars(cheap.cost_of(usage)), 197'963, "cost");
}

TEST_CASE("Rates: cost_of is free at the default rates") {
    const Rates free_of_charge;

    expect_eq(
        micro_dollars(free_of_charge.cost_of({.input_tokens = 5, .output_tokens = 5})), 0, "cost");
}

}  // namespace
