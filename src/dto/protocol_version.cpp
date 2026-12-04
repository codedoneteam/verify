#include "dto/protocol_version.hpp"

#include <algorithm>
#include <array>

namespace verify::dto {
namespace {

constexpr std::array<std::string_view, 3> kLegacyVersions = {
    "2025-11-25",
    "2025-06-18",
    "2025-03-26",
};

}  // namespace

bool is_legacy_protocol_version(std::string_view version) noexcept {
    return std::ranges::find(kLegacyVersions, version) != kLegacyVersions.end();
}

bool is_supported_protocol_version(std::string_view version) noexcept {
    return version == kModernProtocolVersion || is_legacy_protocol_version(version);
}

json::Array supported_protocol_versions() {
    json::Array versions;
    versions.emplace_back(kModernProtocolVersion);
    for (const std::string_view version : kLegacyVersions) {
        versions.emplace_back(version);
    }
    return versions;
}

}  // namespace verify::dto
