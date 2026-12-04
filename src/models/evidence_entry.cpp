#include "models/evidence_entry.hpp"

#include <algorithm>

namespace verify::models {

bool EvidenceEntry::observed(EvidenceOrigin origin) const noexcept {
    return std::ranges::find(observed_via, origin) != observed_via.end();
}

std::string_view EvidenceEntry::access_level() const noexcept {
    if (observed(EvidenceOrigin::FetchText)) {
        return "fetched_text_excerpt";
    }
    if (observed(EvidenceOrigin::FetchDocument)) {
        return "fetched_document";
    }
    if (observed(EvidenceOrigin::NativeCitation)) {
        return "citation_only";
    }
    return "search_result_metadata";
}

}  // namespace verify::models
