#include "services/evidence_registry.hpp"

#include <stdexcept>
#include <string>

#include "models/evidence_origin.hpp"
#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using mini_test::expect_throws;
using verify::json::items;
using verify::json::member;
using verify::json::text_member;
using verify::json::Value;
using verify::models::EvidenceOrigin;
using verify::services::EvidenceRegistry;
using verify::test_support::parse;

Value entries_of(const EvidenceRegistry& registry) {
    return registry.to_json();
}

TEST_CASE("EvidenceRegistry: add records what a search result told about a source") {
    EvidenceRegistry registry;

    registry.add(
        {.url = "https://example.org/a",
         .title = "Title A",
         .origin = EvidenceOrigin::SearchResult,
         .text = "snippet",
         .page_age = "2 days"});

    expect_eq(
        entries_of(registry),
        parse(
            R"([{"id":"S1","url":"https://example.org/a","title":"Title A","published_at":null,)"
            R"("retrieved_at":null,"observed_via":["web_search_result"],)"
            R"("excerpts":[{"kind":"web_search_result","text":"snippet","truncated":false}],)"
            R"("page_age_reported_by_search":"2 days","access_level":"search_result_metadata"}])"),
        "entries");
}

TEST_CASE("EvidenceRegistry: to_json is empty for a registry that has seen nothing") {
    const EvidenceRegistry registry;

    expect_eq(entries_of(registry), parse("[]"), "entries");
}

TEST_CASE("EvidenceRegistry: add numbers sources by first sight and to_json orders them by URL") {
    EvidenceRegistry registry;

    registry.add({.url = "https://example.org/b"});
    registry.add({.url = "https://example.org/a"});

    const Value entries = entries_of(registry);
    expect_eq(text_member(items(entries).at(0), "url"), "https://example.org/a", "first listed");
    expect_eq(text_member(items(entries).at(0), "id"), "S2", "its id");
    expect_eq(text_member(items(entries).at(1), "url"), "https://example.org/b", "second listed");
    expect_eq(text_member(items(entries).at(1), "id"), "S1", "its id");
}

TEST_CASE("EvidenceRegistry: add merges every sighting of one URL into one entry") {
    EvidenceRegistry registry;

    registry.add({.url = "https://example.org/a", .origin = EvidenceOrigin::SearchResult});
    registry.add({.url = "https://example.org/a", .origin = EvidenceOrigin::NativeCitation});
    registry.add(
        {.url = "https://example.org/a", .origin = EvidenceOrigin::FetchText, .text = "page text"});

    const Value entries = entries_of(registry);
    expect_eq(items(entries).size(), 1U, "entries");
    expect_eq(
        member(items(entries).at(0), "observed_via"),
        parse(R"(["web_search_result","native_citation","web_fetch_text"])"),
        "observed via");
    expect_eq(
        text_member(items(entries).at(0), "access_level"), "fetched_text_excerpt", "access level");
}

TEST_CASE("EvidenceRegistry: add lists an origin once however often the source was seen that way") {
    EvidenceRegistry registry;

    registry.add({.url = "https://example.org/a", .origin = EvidenceOrigin::SearchResult});
    registry.add({.url = "https://example.org/a", .origin = EvidenceOrigin::SearchResult});
    registry.add({.url = "https://example.org/a", .origin = EvidenceOrigin::NativeCitation});
    registry.add({.url = "https://example.org/a", .origin = EvidenceOrigin::SearchResult});

    expect_eq(
        member(items(entries_of(registry)).at(0), "observed_via"),
        parse(R"(["web_search_result","native_citation"])"),
        "observed via");
}

TEST_CASE("EvidenceRegistry: add treats URLs that differ in parameters or slash as different") {
    EvidenceRegistry registry;

    registry.add({.url = "https://example.org/a"});
    registry.add({.url = "https://example.org/a?x=1"});
    registry.add({.url = "https://example.org/a/"});

    expect_eq(items(entries_of(registry)).size(), 3U, "entries");
}

TEST_CASE("EvidenceRegistry: add ignores a sighting whose URL is not a plain http(s) URL") {
    const char* const urls[] = {
        "",
        "not a url",
        "ftp://example.org/",
        "https://user:secret@example.org/",
        "https://example.org/a b",
    };
    EvidenceRegistry registry;

    for (const char* url : urls) {
        registry.add({.url = url});
    }

    expect_eq(items(entries_of(registry)).size(), 0U, "entries");
}

TEST_CASE("EvidenceRegistry: add keeps the first title and fills a missing one") {
    EvidenceRegistry registry;

    registry.add({.url = "https://example.org/a", .title = ""});
    registry.add({.url = "https://example.org/a", .title = "First title"});
    registry.add({.url = "https://example.org/a", .title = "Second title"});

    expect_eq(text_member(items(entries_of(registry)).at(0), "title"), "First title", "title");
}

TEST_CASE("EvidenceRegistry: add remembers the latest fetch time and page age") {
    EvidenceRegistry registry;

    registry.add({.url = "https://example.org/a", .retrieved_at = "t1", .page_age = "1 day"});
    registry.add({.url = "https://example.org/a", .retrieved_at = "t2", .page_age = ""});

    const Value entry = items(entries_of(registry)).at(0);
    expect_eq(text_member(entry, "retrieved_at"), "t2", "retrieved at");
    expect_eq(text_member(entry, "page_age_reported_by_search"), "1 day", "page age");
}

TEST_CASE("EvidenceRegistry: add stores an identical excerpt once and different ones apart") {
    EvidenceRegistry registry;

    registry.add(
        {.url = "https://example.org/a", .origin = EvidenceOrigin::NativeCitation, .text = "same"});
    registry.add(
        {.url = "https://example.org/a", .origin = EvidenceOrigin::NativeCitation, .text = "same"});
    registry.add(
        {.url = "https://example.org/a",
         .origin = EvidenceOrigin::NativeCitation,
         .text = "other"});
    registry.add(
        {.url = "https://example.org/a", .origin = EvidenceOrigin::SearchResult, .text = "same"});

    expect_eq(
        items(member(items(entries_of(registry)).at(0), "excerpts")).size(),
        3U,
        "same text from the same origin once, from another origin separately");
}

TEST_CASE("EvidenceRegistry: add keeps an excerpt of exactly 8192 bytes whole") {
    EvidenceRegistry registry;

    registry.add({.url = "https://example.org/a", .text = std::string(8192, 'a')});

    const Value excerpt = items(member(items(entries_of(registry)).at(0), "excerpts")).at(0);
    expect_eq(text_member(excerpt, "text").size(), 8192U, "length");
    expect_eq(member(excerpt, "truncated"), Value(false), "truncated");
}

TEST_CASE("EvidenceRegistry: add cuts a longer excerpt at 8192 bytes and says so") {
    EvidenceRegistry registry;

    registry.add({.url = "https://example.org/a", .text = std::string(9000, 'a')});

    const Value excerpt = items(member(items(entries_of(registry)).at(0), "excerpts")).at(0);
    expect_eq(text_member(excerpt, "text").size(), 8192U, "length");
    expect_eq(member(excerpt, "truncated"), Value(true), "truncated");
}

TEST_CASE("EvidenceRegistry: add never splits a multi-byte character when it cuts an excerpt") {
    struct Case {
        const char* label;
        std::string text;
        std::size_t kept;
    };
    const Case cases[] = {
        {"two-byte character across the limit", std::string(8191, 'a') + "é", 8191},
        {"four-byte character across the limit", std::string(8190, 'a') + "😀", 8190},
        {"character that ends exactly at the limit", std::string(8190, 'a') + "é" + "b", 8192},
    };

    for (const Case& test : cases) {
        EvidenceRegistry registry;
        registry.add({.url = "https://example.org/a", .text = test.text});

        const Value excerpt = items(member(items(entries_of(registry)).at(0), "excerpts")).at(0);

        expect_eq(text_member(excerpt, "text").size(), test.kept, test.label);
    }
}

TEST_CASE("EvidenceRegistry: add accepts 10000 sources and refuses the next one") {
    EvidenceRegistry registry;
    for (int i = 0; i < 10000; ++i) {
        registry.add({.url = "https://example.org/" + std::to_string(i)});
    }

    expect_throws<std::runtime_error>(
        [&] { registry.add({.url = "https://example.org/one-too-many"}); },
        "Evidence exceeds technical capacity",
        "10001st source");
    registry.add({.url = "https://example.org/0", .origin = EvidenceOrigin::NativeCitation});
    expect_eq(items(entries_of(registry)).size(), 10000U, "a known source can still be extended");
}

TEST_CASE("EvidenceRegistry: contains matches the URL exactly") {
    EvidenceRegistry registry;
    registry.add({.url = "https://example.org/a"});

    expect(registry.contains("https://example.org/a"), "same URL");
    expect(!registry.contains("https://example.org/A"), "other case");
    expect(!registry.contains("https://example.org/a/"), "trailing slash");
    expect(!registry.contains("https://example.org/a?x=1"), "query");
    expect(!registry.contains(""), "empty");
}

}  // namespace
