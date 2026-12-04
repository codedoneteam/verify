#include "services/http_post.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "models/provider.hpp"
#include "models/stage.hpp"
#include "services/provider_log.hpp"
#include "services/upstream_error.hpp"
#include "support/file_lines.hpp"
#include "support/json_builders.hpp"
#include "support/temp_dir.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using mini_test::expect_throws;
using mini_test::require_eq;
using verify::json::member;
using verify::json::text_member;
using verify::json::unsigned_number;
using verify::models::Provider;
using verify::models::Stage;
using verify::services::http_post;
using verify::services::http_post_with_log;
using verify::services::PostRequest;
using verify::services::ProviderLog;
using verify::services::UpstreamError;
using verify::test_support::file_lines;
using verify::test_support::parse;
using verify::test_support::TempDir;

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

TEST_CASE("http_post_with_log: records a failed request with its stage, its code and no status") {
    const TempDir directory;
    const auto file = directory.path() / "verify.log";
    const ProviderLog log(file);
    PostRequest request = request_to("http://example.org/", Provider::OpenAI);
    request.stage = Stage::Astra;

    expect_throws<UpstreamError>(
        [&] { static_cast<void>(http_post_with_log(request, log)); },
        "OpenAI transport error",
        "the failure still reaches the caller");

    const std::vector<std::string> lines = file_lines(file);
    require_eq(lines.size(), std::size_t{1}, "one line");
    const auto record = parse(lines[0]);
    expect_eq(text_member(record, "provider"), "OpenAI", "provider");
    expect_eq(text_member(record, "stage"), "astra", "stage");
    expect_eq(text_member(record, "outcome"), "error", "outcome");
    expect_eq(text_member(record, "code"), "HTTP_TRANSPORT", "code");
    expect(text_member(record, "reason").starts_with("OpenAI transport error"), "reason");
    expect_eq(unsigned_number(member(record, "status")), std::uint64_t{0}, "status");
}

TEST_CASE("http_post_with_log: records every failed request on a line of its own") {
    const TempDir directory;
    const auto file = directory.path() / "verify.log";
    const ProviderLog log(file);

    for (const Provider provider : {Provider::Claude, Provider::OpenAI}) {
        expect_throws<UpstreamError>(
            [&] {
                static_cast<void>(
                    http_post_with_log(request_to("ftp://example.org/", provider), log));
            },
            "transport error",
            "the failure");
    }

    const std::vector<std::string> lines = file_lines(file);
    require_eq(lines.size(), std::size_t{2}, "two lines");
    expect_eq(text_member(parse(lines[0]), "provider"), "Claude", "first");
    expect_eq(text_member(parse(lines[1]), "provider"), "OpenAI", "second");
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
