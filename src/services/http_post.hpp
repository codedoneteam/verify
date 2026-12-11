#pragma once

#include "json/access.hpp"
#include "services/post_request.hpp"
#include "services/provider_log.hpp"

namespace verify::services {










[[nodiscard]] json::Value http_post(const PostRequest& request);



[[nodiscard]] json::Value http_post_with_log(const PostRequest& request, const ProviderLog& log);

}
