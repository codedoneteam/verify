#pragma once

#include <cstdint>
#include <string_view>

namespace verify::models {


enum class EvidenceOrigin : std::uint8_t { SearchResult, NativeCitation, FetchText, FetchDocument };


[[nodiscard]] std::string_view origin_name(EvidenceOrigin origin) noexcept;

}
