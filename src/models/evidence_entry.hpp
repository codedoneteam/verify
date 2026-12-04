#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "models/evidence_origin.hpp"

namespace verify::models {

/// A source seen during a review: where it came from and how much of it was actually read.
struct EvidenceEntry {
    /// A quoted or fetched piece of the source.
    struct Excerpt {
        EvidenceOrigin origin{EvidenceOrigin::SearchResult};
        std::string text;
        bool truncated{false};

        bool operator==(const Excerpt&) const = default;
    };

    std::string id;
    std::string url;
    std::string title;
    std::string retrieved_at;  ///< Empty until a fetch reports it.
    std::string page_age;      ///< Empty unless search reported one.
    std::vector<EvidenceOrigin> observed_via;
    std::vector<Excerpt> excerpts;

    /// True when the source was seen in the given way.
    [[nodiscard]] bool observed(EvidenceOrigin origin) const noexcept;

    /// How much of the source was seen, strongest evidence first. Metadata alone is not proof.
    [[nodiscard]] std::string_view access_level() const noexcept;
};

}  // namespace verify::models
