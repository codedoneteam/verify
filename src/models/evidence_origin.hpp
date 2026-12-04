#pragma once

#include <cstdint>
#include <string_view>

namespace verify::models {

/// How a source became known during a review.
enum class EvidenceOrigin : std::uint8_t { SearchResult, NativeCitation, FetchText, FetchDocument };

/// Wire name of `origin`, as the models see it in the evidence registry.
[[nodiscard]] std::string_view origin_name(EvidenceOrigin origin) noexcept;

}  // namespace verify::models
