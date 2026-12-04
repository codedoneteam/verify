#pragma once

#include "json/access.hpp"
#include "services/post_request.hpp"

namespace verify::services {

/// Sends `request` over HTTPS and returns the parsed JSON object. A server-sent event stream is
/// assembled into the response it describes first.
///
/// The connection is strict: TLS is verified, plain http and redirects are refused, no proxy is
/// used, and a response above 128 MiB is a failure. Nothing is retried.
///
/// @throws UpstreamError with the code TIMEOUT, HTTP_TRANSPORT, HTTP_<status>, INVALID_STREAM,
///         INVALID_RESPONSE, STREAM_ERROR or INCOMPLETE_RESPONSE.
[[nodiscard]] json::Value http_post(const PostRequest& request);

}  // namespace verify::services
