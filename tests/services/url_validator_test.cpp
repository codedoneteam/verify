#include "services/url_validator.hpp"

#include <string>

#include "support/test.hpp"

namespace {

using mini_test::expect;
using verify::services::is_valid_http_url;

TEST_CASE("is_valid_http_url: accepts absolute http and https URLs that have a host") {
    const char* const urls[] = {
        "https://example.org",
        "http://example.org",
        "https://example.org/path?query=1#fragment",
        "https://sub.example.org:8443/a/b",
        "https://[::1]/index",
        "https://127.0.0.1/",
        "https://example.org/wiki/Foo_(bar)",
    };

    for (const char* url : urls) {
        expect(is_valid_http_url(url), url);
    }
}

TEST_CASE("is_valid_http_url: rejects other schemes and URLs without a host") {
    const char* const urls[] = {
        "",
        "example.org",
        "//example.org",
        "ftp://example.org/",
        "file:///etc/passwd",
        "javascript:alert(1)",
        "mailto:someone@example.org",
        "https://",
        "http://:80/",
        "HTTPS://example.org",
    };

    for (const char* url : urls) {
        expect(!is_valid_http_url(url), url);
    }
}

TEST_CASE("is_valid_http_url: rejects user info, whitespace and markup characters") {
    struct Case {
        const char* label;
        const char* url;
    };
    const Case cases[] = {
        {"user and password", "https://user:secret@example.org/"},
        {"user only", "https://user@example.org/"},
        {"space in the host", "https://exa mple.org/"},
        {"space in the path", "https://example.org/a b"},
        {"tab", "https://example.org/\t"},
        {"newline", "https://example.org/\n"},
        {"carriage return", "https://example.org/\r"},
        {"opening angle bracket", "https://example.org/<b>"},
        {"closing angle bracket", "https://example.org/a>"},
        {"backslash", "https://example.org/a\\b"},
        {"double quote", "https://example.org/a\"b"},
    };

    for (const Case& test : cases) {
        expect(!is_valid_http_url(test.url), test.label);
    }
}

TEST_CASE("is_valid_http_url: accepts a URL of 8192 bytes and rejects one of 8193") {
    const std::string prefix = "https://example.org/";

    expect(is_valid_http_url(prefix + std::string(8192 - prefix.size(), 'a')), "8192 bytes");
    expect(!is_valid_http_url(prefix + std::string(8193 - prefix.size(), 'a')), "8193 bytes");
}

}  // namespace
