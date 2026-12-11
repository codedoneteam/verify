#include "text/log_text.hpp"

#include <cstddef>
#include <string>
#include <vector>

#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using verify::text::log_text;

constexpr std::size_t kNoLimit = 10000;

TEST_CASE("log_text: turns control characters into spaces so that the text stays on one line") {
    expect_eq(log_text("a\nb\tc\r\nd", {}, kNoLimit), "a b c  d", "line breaks and tabs");

    std::string odd = "x-y-z";
    odd[1] = '\0';
    odd[3] = '\x7F';
    expect_eq(log_text(odd, {}, kNoLimit), "x y z", "NUL and DEL");
}

TEST_CASE("log_text: counts 0x1F as the last control character, and space and tilde as text") {
    std::string text = "a-b c~d";
    text[1] = '\x1F';

    expect_eq(log_text(text, {}, kNoLimit), "a b c~d", "0x1F, space and 0x7E");
}

TEST_CASE("log_text: replaces every occurrence of a secret") {
    const std::vector<std::string> secrets = {"first-secret-key", "second-secret-key"};

    expect_eq(
        log_text("a first-secret-key b second-secret-key c first-secret-key", secrets, kNoLimit),
        "a [redacted] b [redacted] c [redacted]",
        "occurrences");
}

TEST_CASE("log_text: does not look for a secret inside the text it has put in its place") {
    // `redacted` is part of the marker `[redacted]`: a search that went on from the middle of the
    // marker would find it again and never stop.
    expect_eq(
        log_text("a redacted b redacted", {"redacted"}, kNoLimit),
        "a [redacted] b [redacted]",
        "a secret that is part of the marker");
}

TEST_CASE("log_text: ignores a secret of fewer than 8 bytes, which would hide ordinary words") {
    const std::vector<std::string> secrets = {"seven77", "", "key"};

    expect_eq(log_text("seven77 key", secrets, kNoLimit), "seven77 key", "short secrets");
}

TEST_CASE("log_text: looks for a secret of exactly 8 bytes") {
    const std::vector<std::string> secrets = {"eight888"};

    expect_eq(log_text("an eight888 here", secrets, kNoLimit), "an [redacted] here", "8 bytes");
}

TEST_CASE("log_text: masks what is shaped like an API key") {
    struct Case {
        const char* label;
        const char* text;
        const char* expected;
    };
    const Case cases[] = {
        {"a masked key of OpenAI",
         "Incorrect API key provided: sk-proj-********************abcd. Find it at the site.",
         "Incorrect API key provided: sk-[redacted]. Find it at the site."},
        {"a key of Anthropic",
         "key sk-ant-api03-AbC_def-123 was rejected",
         "key sk-[redacted] was rejected"},
        {"a key in parentheses", "(sk-abcdef)", "(sk-[redacted])"},
        {"a key at the start of the text", "sk-abcd rest", "sk-[redacted] rest"},
        {"two keys", "sk-aaaa and sk-bbbb", "sk-[redacted] and sk-[redacted]"},
    };

    for (const Case& test : cases) {
        expect_eq(log_text(test.text, {}, kNoLimit), test.expected, test.label);
    }
}

TEST_CASE("log_text: leaves alone what only looks a little like a key") {
    struct Case {
        const char* label;
        const char* text;
    };
    const Case cases[] = {
        {"three characters after the prefix", "sk-abc"},
        {"the prefix alone", "sk-"},
        {"inside a word", "risk-adjusted returns"},
        {"after a digit", "9sk-abcdef"},
        {"after an underscore", "_sk-abcdef"},
        {"the letters without a hyphen", "skabcdef"},
    };

    for (const Case& test : cases) {
        expect_eq(log_text(test.text, {}, kNoLimit), test.text, test.label);
    }
}

TEST_CASE("log_text: leaves a text of exactly the limit alone and cuts one byte more") {
    expect_eq(log_text(std::string(20, 'a'), {}, 20), std::string(20, 'a'), "at the limit");
    expect_eq(log_text(std::string(21, 'a'), {}, 20), std::string(17, 'a') + "...", "one over");
}

TEST_CASE("log_text: does not cut a multi-byte character in two") {
    // Ten letters of two bytes each; the limit of 10 leaves room for 7 bytes before the dots, and
    // the seventh byte is the middle of the fourth letter.
    std::string text;
    for (int index = 0; index < 10; ++index) {
        text += "\xC3\xA9";
    }

    expect_eq(log_text(text, {}, 10), "\xC3\xA9\xC3\xA9\xC3\xA9...", "cut at a boundary");
}

TEST_CASE("log_text: copes with a limit that has no room for more than the dots") {
    expect_eq(log_text("abcdef", {}, 3), "...", "limit 3");
    expect_eq(log_text("abcdef", {}, 2), "..", "limit 2");
    expect_eq(log_text("abcdef", {}, 0), "", "limit 0");
}

TEST_CASE("log_text: removes a secret before it cuts, so that no piece of it is left") {
    const std::vector<std::string> secrets = {"super-secret-value"};
    const std::string text = "aaaa" + secrets.front();

    const std::string result = log_text(text, secrets, 12);

    expect_eq(result, "aaaa[reda...", "redacted, then cut");
    expect(result.find("secret") == std::string::npos, "no piece of the secret");
}

TEST_CASE("log_text: gives nothing back for nothing") {
    expect_eq(log_text("", {"a-secret-value"}, 10), "", "empty message");
}

}  // namespace
