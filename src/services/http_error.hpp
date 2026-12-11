#pragma once

#include <string_view>

#include "models/provider.hpp"
#include "services/upstream_error.hpp"

namespace verify::services {










[[nodiscard]] UpstreamError http_error(
    models::Provider provider, long status, std::string_view body);

}
