#pragma once

#include <string_view>

namespace verify::services {



[[nodiscard]] bool is_valid_http_url(std::string_view url);

}
