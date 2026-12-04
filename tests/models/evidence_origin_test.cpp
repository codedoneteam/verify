#include "models/evidence_origin.hpp"

#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::models::EvidenceOrigin;
using verify::models::origin_name;

TEST_CASE("origin_name: names every origin the way the evidence shows it to the models") {
    struct Case {
        EvidenceOrigin origin;
        const char* name;
    };
    const Case cases[] = {
        {EvidenceOrigin::SearchResult, "web_search_result"},
        {EvidenceOrigin::NativeCitation, "native_citation"},
        {EvidenceOrigin::FetchText, "web_fetch_text"},
        {EvidenceOrigin::FetchDocument, "web_fetch_document"},
    };

    for (const Case& test : cases) {
        expect_eq(origin_name(test.origin), test.name, test.name);
    }
}

TEST_CASE("origin_name: falls back to unknown for a value outside the enumeration") {
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): an invalid value is the point
    const EvidenceOrigin invalid = static_cast<EvidenceOrigin>(99);

    expect_eq(origin_name(invalid), "unknown", "origin 99");
}

}  // namespace
