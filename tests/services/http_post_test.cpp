#include "services/http_post.hpp"

#include <chrono>
#include <string>

#include "models/provider.hpp"
#include "services/upstream_error.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using mini_test::expect_throws;
using verify::models::Provider;
using verify::services::http_post;
using verify::services::PostRequest;
using verify::services::UpstreamError;

PostRequest request_to(const std::string& url, Provider provider = Provider::Claude) {
    return {
        .provider = provider,
        .url = url,
        .body = "{}",
        .headers = {"Content-Type: application/json"},
        .timeout = std::chrono::seconds(5),
    };
}

/// The code of the failure of `request`; empty when it did not fail.
std::string failure_code(const PostRequest& request) {
    try {
        static_cast<void>(http_post(request));
    } catch (const UpstreamError& error) {
        return error.code;
    }
    return {};
}

TEST_CASE("http_post: refuses every URL that is not https, before any connection is made") {
    const char* const urls[] = {
        "http://example.org/",
        "ftp://example.org/",
        "file:///etc/hosts",
        "gopher://example.org/",
    };

    for (const char* url : urls) {
        expect_eq(failure_code(request_to(url)), "HTTP_TRANSPORT", url);
    }
}

TEST_CASE("http_post: reports a malformed URL as a transport failure") {
    expect_eq(failure_code(request_to("not a url")), "HTTP_TRANSPORT", "not a url");
}

TEST_CASE("http_post: names the provider in the failure and nothing else about the request") {
    expect_throws<UpstreamError>(
        [] { static_cast<void>(http_post(request_to("http://example.org/", Provider::Claude))); },
        "Claude transport error",
        "Claude");
    expect_throws<UpstreamError>(
        [] { static_cast<void>(http_post(request_to("http://example.org/", Provider::OpenAI))); },
        "OpenAI transport error",
        "OpenAI");
}

}  // namespace
