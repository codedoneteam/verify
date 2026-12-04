#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>

#include "json/access.hpp"
#include "models/evidence_entry.hpp"
#include "models/evidence_origin.hpp"

namespace verify::services {

/// The sources a review has seen, keyed by their exact URL: the URL is not normalized, so two
/// spellings of one page are two entries. Belongs to one review and is not thread-safe.
class EvidenceRegistry {
public:
    /// One sighting of a source.
    struct Observation {
        std::string url;
        // The empty initializers are for callers who name only some members: GCC warns about every
        // member that a designated initializer leaves out unless it has a default of its own. For
        // clang-tidy they are redundant.
        // NOLINTBEGIN(readability-redundant-member-init)
        std::string title{};
        models::EvidenceOrigin origin{models::EvidenceOrigin::SearchResult};
        std::string text{};          ///< Quoted or fetched text; may be empty.
        std::string retrieved_at{};  ///< Fetch time reported by the provider; may be empty.
        std::string page_age{};      ///< Page age reported by search; may be empty.
        // NOLINTEND(readability-redundant-member-init)
    };

    /// Records `observation`. A sighting whose URL is not a plain http(s) URL is ignored.
    /// @throws std::runtime_error when the registry is full.
    void add(const Observation& observation);

    /// True when `url` is exactly the URL of a recorded source.
    [[nodiscard]] bool contains(std::string_view url) const;

    /// The entries as handed to the models: a JSON array ordered by URL.
    [[nodiscard]] json::Array to_json() const;

private:
    std::map<std::string, models::EvidenceEntry, std::less<>> entries_;
};

}  // namespace verify::services
