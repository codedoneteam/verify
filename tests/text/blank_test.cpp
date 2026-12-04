#include "text/blank.hpp"

#include <string>
#include <string_view>

#include "support/test.hpp"

namespace {

using mini_test::expect;
using verify::text::is_blank;

TEST_CASE("is_blank: is true for empty text and for text of space, tab, CR and LF only") {
    const std::string_view texts[] = {"", " ", "   ", "\t", "\r\n", " \t\r\n ", "\n\n\n"};

    for (const std::string_view text : texts) {
        expect(is_blank(text), "blank text of " + std::to_string(text.size()) + " bytes");
    }
}

TEST_CASE("is_blank: is false as soon as any other character is present") {
    const std::string_view texts[] = {
        "x",
        " x ",
        "\vtext",
        "\f",
        "\xC2\xA0",  // a non-breaking space is not blank
        "0",
        std::string_view("\0", 1),  // a NUL byte is a character like any other
    };

    for (const std::string_view text : texts) {
        expect(!is_blank(text), "text of " + std::to_string(text.size()) + " bytes");
    }
}

TEST_CASE("is_blank: can be evaluated at compile time") {
    static_assert(is_blank(""));
    static_assert(is_blank(" \t\r\n"));
    static_assert(!is_blank("a"));
}

}  // namespace
