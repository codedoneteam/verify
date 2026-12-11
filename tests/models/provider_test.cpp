#include "models/provider.hpp"

#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::models::Provider;
using verify::models::provider_name;

TEST_CASE("provider_name: names each provider the way error messages print it") {
    expect_eq(provider_name(Provider::Claude), "Claude", "Claude");
    expect_eq(provider_name(Provider::OpenAI), "OpenAI", "OpenAI");
    expect_eq(provider_name(Provider::DeepSeek), "DeepSeek", "DeepSeek");
    expect_eq(provider_name(Provider::Gemini), "Gemini", "Gemini");
}

TEST_CASE("provider_name: falls back to unknown for a value outside the enumeration") {
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): an invalid value is the point
    const Provider invalid = static_cast<Provider>(99);

    expect_eq(provider_name(invalid), "unknown", "provider 99");
}

}  // namespace
