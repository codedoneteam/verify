#include "models/evidence_origin.hpp"

namespace verify::models {

std::string_view origin_name(EvidenceOrigin origin) noexcept {
    switch (origin) {
        case EvidenceOrigin::SearchResult:
            return "web_search_result";
        case EvidenceOrigin::NativeCitation:
            return "native_citation";
        case EvidenceOrigin::FetchText:
            return "web_fetch_text";
        case EvidenceOrigin::FetchDocument:
            return "web_fetch_document";
    }
    return "unknown";
}

}  // namespace verify::models
