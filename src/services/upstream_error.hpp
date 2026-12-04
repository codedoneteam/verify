#pragma once

#include <stdexcept>
#include <string>
#include <utility>

namespace verify::services {

/// A call to a provider failed. The message is safe to log: it never contains a response body or a
/// credential.
struct UpstreamError : std::runtime_error {
    UpstreamError(std::string error_code, const std::string& message)
        : std::runtime_error(message), code(std::move(error_code)) {}

    std::string code;  ///< Stable identifier such as TIMEOUT, HTTP_429 or INVALID_RESPONSE.
};

}  // namespace verify::services
