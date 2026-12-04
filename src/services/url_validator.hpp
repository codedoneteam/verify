#pragma once

#include <string_view>

namespace verify::services {

/// True when `url` is an absolute http(s) URL with a host, without user info, whitespace or markup
/// characters, and at most 8192 bytes long. Only such URLs can be evidence or appear in an answer.
[[nodiscard]] bool is_valid_http_url(std::string_view url);

}  // namespace verify::services
