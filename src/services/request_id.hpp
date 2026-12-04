#pragma once

#include <string>
#include <string_view>

namespace verify::services {

/// The request id that a line of the response headers carries: `request-id: req_...` of Claude or
/// `x-request-id: ...` of OpenAI, with the name in any letter case. Empty for any other line and
/// for a value that is not a plain id (letters, digits, `_`, `-` and `.`, up to 100 of them): the
/// id goes into the log file, and a provider's header must not be able to put anything else there.
[[nodiscard]] std::string request_id_of_header(std::string_view line);

}  // namespace verify::services
