#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

#include "models/usage.hpp"

namespace verify::services {

/// The most of a message of a provider that an `UpstreamError` keeps.
inline constexpr std::size_t kMaxProviderTextBytes = 4096;

/// A call to a provider failed. The message is safe to log and to show: it never contains a
/// response body, a message of the provider or a credential.
struct UpstreamError : std::runtime_error {
    UpstreamError(std::string error_code, const std::string& message)
        : std::runtime_error(message), code(std::move(error_code)) {}

    std::string code;  ///< Stable identifier such as TIMEOUT, HTTP_429 or INVALID_RESPONSE.

    /// The HTTP status of the answer; 0 when there was none, as in a transport failure. Whoever
    /// saw the answer sets it.
    int http_status = 0;
    /// The id the provider gave the request in its headers; may be empty.
    std::string request_id;

    /// What the provider named the error and what it said. Meant for the log file alone, which
    /// cleans it first; never for a user, because the message may quote the request.
    std::string provider_error_type;
    std::string provider_message;

    /// What a stream that broke off had counted by then. It is a lower bound: the provider tells
    /// the output tokens of a Claude response only at its end. Zero when nothing was streamed.
    models::Usage usage;
};

}  // namespace verify::services
