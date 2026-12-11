#include "services/final_url_check.hpp"

#include <initializer_list>
#include <string>

#include "models/failure.hpp"
#include "services/evidence_registry.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using mini_test::expect_throws;
using verify::models::Failure;
using verify::models::Stage;
using verify::services::EvidenceRegistry;
using verify::services::require_known_urls;

EvidenceRegistry registry_of(std::initializer_list<const char*> urls) {
    EvidenceRegistry registry;
    for (const char* url : urls) {
        registry.add({.url = url});
    }
    return registry;
}

TEST_CASE("require_known_urls: accepts text without links") {
    const EvidenceRegistry registry = registry_of({"https://example.org/a"});
    const char* const texts[] = {
        "",
        "Eight planets.",
        "httpd is a web server",
        "the http protocol",
        "see http: or https:/ for syntax",
    };

    for (const char* text : texts) {
        require_known_urls(text, {registry});
    }
}

TEST_CASE("require_known_urls: accepts a Markdown link to a known source") {
    const EvidenceRegistry registry = registry_of({"https://example.org/a"});

    require_known_urls("See [the source](https://example.org/a) for details.", {registry});
}

TEST_CASE("require_known_urls: accepts a known link followed by sentence punctuation") {
    const EvidenceRegistry registry = registry_of({"https://example.org/a"});
    const char* const punctuation[] = {".", ",", ";", ":", "!", "?", "*", "'", "?!", ").", "!!!"};

    for (const char* mark : punctuation) {
        require_known_urls(std::string("See https://example.org/a") + mark, {registry});
    }
}

TEST_CASE("require_known_urls: accepts a known link inside brackets, quotes and code") {
    const EvidenceRegistry registry = registry_of({"https://example.org/a"});
    const char* const texts[] = {
        "(https://example.org/a)",
        "[https://example.org/a]",
        "<https://example.org/a>",
        "`https://example.org/a`",
        "\"https://example.org/a\"",
        "https://example.org/a\nnext line",
    };

    for (const char* text : texts) {
        require_known_urls(text, {registry});
    }
}

TEST_CASE("require_known_urls: keeps the parentheses that belong to a known link") {
    const EvidenceRegistry registry = registry_of({"https://example.org/wiki/Foo_(bar)"});

    require_known_urls("https://example.org/wiki/Foo_(bar)", {registry});
    require_known_urls("[Foo](https://example.org/wiki/Foo_(bar))", {registry});
}

TEST_CASE("require_known_urls: keeps the closing bracket of an IPv6 address") {
    const EvidenceRegistry registry = registry_of({"https://[2001:db8::1]/a"});

    require_known_urls("See [the source](https://[2001:db8::1]/a).", {registry});
}

TEST_CASE("require_known_urls: accepts a known link that itself ends in punctuation") {
    const EvidenceRegistry registry = registry_of({"https://example.org/a?"});

    require_known_urls("https://example.org/a?", {registry});
}

TEST_CASE("require_known_urls: refuses a link that is not a known source") {
    const EvidenceRegistry registry = registry_of({"https://example.org/a"});
    std::string code;
    Stage stage = Stage::Critique;

    try {
        require_known_urls("[fake](https://evil.example/)", {registry});
    } catch (const Failure& failure) {
        code = failure.code;
        stage = failure.stage;
    }

    expect_eq(code, "UNVERIFIED_URL", "code");
    expect_eq(static_cast<int>(stage), static_cast<int>(Stage::Validation), "stage");
}

TEST_CASE("require_known_urls: explains that the link is absent from the evidence") {
    const EvidenceRegistry registry = registry_of({});

    expect_throws<Failure>(
        [&] { require_known_urls("https://example.org/a", {registry}); },
        "Final answer contains a URL absent from native evidence",
        "empty registry");
}

TEST_CASE("require_known_urls: refuses a known page with changed parameters") {
    const EvidenceRegistry registry = registry_of({"https://example.org/a"});

    expect_throws<Failure>(
        [&] { require_known_urls("https://example.org/a?utm_source=chat", {registry}); },
        "absent from native evidence",
        "extra query");
}

TEST_CASE("require_known_urls: preserves punctuation inside an explicitly delimited URL") {
    const EvidenceRegistry registry = registry_of({"https://example.org/a", "https://example.org/law"});
    const char* const texts[] = {
        "[source](https://example.org/a?)",
        "[source]( https://example.org/a?)",
        "<https://example.org/a?>",
        "[акт](https://example.org/law!)",
        "[акт](https://example.org/law\\!)",
        "See [the source][law].\n\n[law]: https://example.org/law!",
        "[law]:\n  https://example.org/law!",
    };

    for (const char* text : texts) {
        expect_throws<Failure>(
            [&] { require_known_urls(text, {registry}); }, "absent from native evidence", text);
    }
}

TEST_CASE("require_known_urls: accepts known URLs in Markdown reference definitions") {
    const EvidenceRegistry registry = registry_of({"https://example.org/law!"});

    require_known_urls("See [the source][law].\n\n[law]: https://example.org/law!", {registry});
}

TEST_CASE("require_known_urls: refuses a known page under another scheme or spelling") {
    const EvidenceRegistry registry = registry_of({"https://example.org/a"});
    const char* const texts[] = {
        "http://example.org/a",
        "https://example.org/A",
        "https://example.org/a/",
        "HTTPS://example.org/a",
        "https://EXAMPLE.ORG/a",
    };

    for (const char* text : texts) {
        expect_throws<Failure>(
            [&] { require_known_urls(text, {registry}); }, "absent from native evidence", text);
    }
}

TEST_CASE("require_known_urls: refuses the text when any one of several links is unknown") {
    const EvidenceRegistry registry =
        registry_of({"https://example.org/a", "https://example.org/b"});

    require_known_urls("https://example.org/a, https://example.org/b", {registry});
    expect_throws<Failure>(
        [&] {
            require_known_urls(
                "https://example.org/a, https://example.org/b and https://example.org/c", {registry});
        },
        "absent from native evidence",
        "third link");
}

}  // namespace
