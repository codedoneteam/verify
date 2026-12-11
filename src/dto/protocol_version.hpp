#pragma once

#include <string_view>

#include "json/access.hpp"

namespace verify::dto {


inline constexpr std::string_view kModernProtocolVersion = "2026-07-28";


inline constexpr std::string_view kProtocolVersionMetaKey =
    "io.modelcontextprotocol/protocolVersion";


inline constexpr std::string_view kDefaultLegacyProtocolVersion = "2025-11-25";


[[nodiscard]] bool is_legacy_protocol_version(std::string_view version) noexcept;


[[nodiscard]] bool is_supported_protocol_version(std::string_view version) noexcept;


[[nodiscard]] json::Array supported_protocol_versions();

}
