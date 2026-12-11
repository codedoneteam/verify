#pragma once

#include <string_view>

#include "json/access.hpp"
#include "models/provider.hpp"
#include "models/usage.hpp"

namespace verify::services {






[[nodiscard]] json::Value decode_sse(models::Provider provider, std::string_view wire);





[[nodiscard]] models::Usage stream_usage(models::Provider provider, std::string_view wire) noexcept;

}
