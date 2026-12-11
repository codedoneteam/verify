#pragma once

#include <string>
#include <string_view>

namespace verify::services {





[[nodiscard]] std::string request_id_of_header(std::string_view line);

}
