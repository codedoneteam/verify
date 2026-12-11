#pragma once

#include <chrono>
#include <string_view>

#include "json/access.hpp"
#include "services/post_request.hpp"
#include "services/provider_record.hpp"
#include "services/upstream_error.hpp"

namespace verify::services {




[[nodiscard]] ProviderRecord success_record(
    const PostRequest& request,
    long status,
    std::string_view request_id,
    std::chrono::milliseconds elapsed,
    const json::Value& response);



[[nodiscard]] ProviderRecord failure_record(
    const PostRequest& request, std::chrono::milliseconds elapsed, const UpstreamError& error);

}
