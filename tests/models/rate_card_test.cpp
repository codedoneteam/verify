#include "models/rate_card.hpp"

#include <cmath>

#include "models/provider.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using verify::models::Provider;
using verify::models::RateCard;
using verify::models::Rates;

TEST_CASE("RateCard: of picks the rates of the provider that is asked for") {
    const RateCard card{
        .claude = Rates{.input_per_million_tokens = 1.0},
        .luna = Rates{.input_per_million_tokens = 2.0},
    };

    expect_eq(
        std::lround(card.of(Provider::Claude)->input_per_million_tokens), 1L, "Claude's rates");
    expect_eq(
        std::lround(card.of(Provider::OpenAI)->input_per_million_tokens), 2L, "OpenAI's rates");
    expect(!card.of(Provider::DeepSeek).has_value(), "DeepSeek has no known rates");
}

TEST_CASE("RateCard: of has nothing for a provider whose prices are not known") {
    const RateCard card{.claude = Rates{}};

    expect(card.of(Provider::Claude).has_value(), "Claude's are known");
    expect(!card.of(Provider::OpenAI).has_value(), "OpenAI's are not");
    expect(!RateCard{}.of(Provider::Claude).has_value(), "a card with nothing in it");
}

}  // namespace
