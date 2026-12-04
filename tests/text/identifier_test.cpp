#include "text/identifier.hpp"

#include <string>
#include <string_view>

#include "support/test.hpp"

namespace {

using mini_test::expect;
using verify::text::is_identifier;

TEST_CASE("is_identifier: accepts lower-case letters, digits and underscores") {
    const std::string_view texts[] = {
        "overloaded_error", "rate_limit_exceeded", "error_529", "a", "_", "0", "a1_b2"};

    for (const std::string_view text : texts) {
        expect(is_identifier(text), text);
    }
}

TEST_CASE("is_identifier: refuses empty text and every other kind of character") {
    const std::string_view texts[] = {
        "",
        "Overloaded",  // a capital
        "over loaded",
        "over-loaded",
        "over:loaded",
        "over.loaded",
        "over\nloaded",
        "\303\274berlastet",                   // an umlaut, as the two bytes of UTF-8, in octal
        std::string_view("over\0loaded", 11),  // a NUL byte is a character like any other
    };

    for (const std::string_view text : texts) {
        expect(!is_identifier(text), "text of " + std::to_string(text.size()) + " bytes");
    }
}

TEST_CASE("is_identifier: accepts 40 characters and no more") {
    expect(is_identifier(std::string(40, 'a')), "40 characters");
    expect(!is_identifier(std::string(41, 'a')), "41 characters");
}

TEST_CASE("is_identifier: can be evaluated at compile time") {
    static_assert(is_identifier("rate_limit_exceeded"));
    static_assert(!is_identifier("Rate limit exceeded"));
    static_assert(!is_identifier(""));
}

}  // namespace
