#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace verify::text {









[[nodiscard]] std::string log_text(
    std::string_view message, const std::vector<std::string>& secrets, std::size_t max_bytes);

}
