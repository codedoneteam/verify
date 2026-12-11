#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

#include "models/usage.hpp"

namespace verify::services {


inline constexpr std::size_t kMaxProviderTextBytes = 4096;



struct UpstreamError : std::runtime_error {
    UpstreamError(std::string error_code, const std::string& message)
        : std::runtime_error(message), code(std::move(error_code)) {}

    std::string code;



    int http_status = 0;

    std::string request_id;



    std::string provider_error_type;
    std::string provider_message;



    models::Usage usage;
};

}
