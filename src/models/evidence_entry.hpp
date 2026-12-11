#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "models/evidence_origin.hpp"

namespace verify::models {


struct EvidenceEntry {

    struct Excerpt {
        EvidenceOrigin origin{EvidenceOrigin::SearchResult};
        std::string text;
        bool truncated{false};

        bool operator==(const Excerpt&) const = default;
    };

    std::string id;
    std::string url;
    std::string title;
    std::string retrieved_at;
    std::string page_age;
    std::vector<EvidenceOrigin> observed_via;
    std::vector<Excerpt> excerpts;


    [[nodiscard]] bool observed(EvidenceOrigin origin) const noexcept;


    [[nodiscard]] std::string_view access_level() const noexcept;
};

}
