#pragma once

#include <string_view>

#include "json/access.hpp"
#include "models/provider.hpp"
#include "models/usage.hpp"

namespace verify::services {

/// Assembles the complete response of a provider from a Server-Sent Events body, in the shape of
/// the same response without streaming. Events are framed by blank lines, never by network packets.
///
/// @throws UpstreamError when the stream reports a failure or an incomplete response.
/// @throws MalformedStream when the stream is malformed, truncated or out of order.
[[nodiscard]] json::Value decode_sse(models::Provider provider, std::string_view wire);

/// What a stream says about the usage of its request, however it ends: complete, failed, cut off or
/// malformed. For a stream that broke off these are the counts of its last usage report, so they
/// are a lower bound; an OpenAI stream reports its usage only in its final event, and a Claude
/// stream the output tokens only in its last one. Zero when the wire says nothing. Never throws.
[[nodiscard]] models::Usage stream_usage(models::Provider provider, std::string_view wire) noexcept;

}  // namespace verify::services
