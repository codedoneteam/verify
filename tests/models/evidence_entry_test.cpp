#include "models/evidence_entry.hpp"

#include <utility>
#include <vector>

#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using verify::models::EvidenceEntry;
using verify::models::EvidenceOrigin;

EvidenceEntry seen_via(std::vector<EvidenceOrigin> origins) {
    EvidenceEntry entry;
    entry.observed_via = std::move(origins);
    return entry;
}

TEST_CASE("EvidenceEntry: access_level is metadata only for a source search merely listed") {
    expect_eq(seen_via({}).access_level(), "search_result_metadata", "never seen");
    expect_eq(
        seen_via({EvidenceOrigin::SearchResult}).access_level(),
        "search_result_metadata",
        "listed by search");
}

TEST_CASE("EvidenceEntry: access_level ranks fetched text above a document above a citation") {
    struct Case {
        std::vector<EvidenceOrigin> origins;
        const char* level;
    };
    const Case cases[] = {
        {{EvidenceOrigin::NativeCitation}, "citation_only"},
        {{EvidenceOrigin::SearchResult, EvidenceOrigin::NativeCitation}, "citation_only"},
        {{EvidenceOrigin::FetchDocument}, "fetched_document"},
        {{EvidenceOrigin::NativeCitation, EvidenceOrigin::FetchDocument}, "fetched_document"},
        {{EvidenceOrigin::FetchText}, "fetched_text_excerpt"},
        {{EvidenceOrigin::NativeCitation, EvidenceOrigin::FetchDocument, EvidenceOrigin::FetchText},
         "fetched_text_excerpt"},
    };

    for (const Case& test : cases) {
        expect_eq(seen_via(test.origins).access_level(), test.level, test.level);
    }
}

TEST_CASE("EvidenceEntry: observed tells which ways of seeing the source were recorded") {
    const EvidenceEntry entry = seen_via({EvidenceOrigin::SearchResult, EvidenceOrigin::FetchText});

    expect(entry.observed(EvidenceOrigin::SearchResult), "search result recorded");
    expect(entry.observed(EvidenceOrigin::FetchText), "fetched text recorded");
    expect(!entry.observed(EvidenceOrigin::NativeCitation), "citation not recorded");
    expect(!entry.observed(EvidenceOrigin::FetchDocument), "document not recorded");
}

}  // namespace
