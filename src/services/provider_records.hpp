#pragma once

#include <chrono>
#include <string_view>

#include "json/access.hpp"
#include "services/post_request.hpp"
#include "services/provider_record.hpp"
#include "services/upstream_error.hpp"

namespace verify::services {

/// The record of a request that was answered with the HTTP `status` and the JSON object
/// `response`: why the provider stopped (`stop_reason` of Claude, `status` of OpenAI with the
/// reason of an incomplete one) and what it used.
[[nodiscard]] ProviderRecord success_record(
    const PostRequest& request,
    long status,
    std::string_view request_id,
    std::chrono::milliseconds elapsed,
    const json::Value& response);

/// The record of a request that failed with `error`, which carries the HTTP status and the request
/// id when there were any. The reason is what the provider said, or else the message of Verify.
[[nodiscard]] ProviderRecord failure_record(
    const PostRequest& request, std::chrono::milliseconds elapsed, const UpstreamError& error);

}  // namespace verify::services
