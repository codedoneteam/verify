#pragma once

#include <string_view>

#include "json/access.hpp"
#include "models/provider.hpp"

namespace verify::services {

/// Assembles the complete response of a provider from a Server-Sent Events body, in the shape of
/// the same response without streaming. Events are framed by blank lines, never by network packets.
///
/// @throws UpstreamError when the stream reports a failure or an incomplete response.
/// @throws MalformedStream when the stream is malformed, truncated or out of order.
[[nodiscard]] json::Value decode_sse(models::Provider provider, std::string_view wire);

}  // namespace verify::services
