#pragma once

#include <string_view>

#include "json/access.hpp"

namespace verify::dto {

/// The protocol generation without a handshake: every request names its version in `params._meta`.
inline constexpr std::string_view kModernProtocolVersion = "2026-07-28";

/// The member of `params._meta` in which a modern client names the protocol version.
inline constexpr std::string_view kProtocolVersionMetaKey =
    "io.modelcontextprotocol/protocolVersion";

/// Answered to `initialize` when the client asks for a version that is not supported.
inline constexpr std::string_view kDefaultLegacyProtocolVersion = "2025-11-25";

/// True for the versions that are negotiated through `initialize`.
[[nodiscard]] bool is_legacy_protocol_version(std::string_view version) noexcept;

/// True for every version this server speaks, legacy and modern.
[[nodiscard]] bool is_supported_protocol_version(std::string_view version) noexcept;

/// All supported versions, newest first: the order clients see in discovery and in errors.
[[nodiscard]] json::Array supported_protocol_versions();

}  // namespace verify::dto
