#include "services/curl_global.hpp"

#include <stdexcept>

#include <curl/curl.h>

namespace verify::services {

CurlGlobal::CurlGlobal() {
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        throw std::runtime_error("curl initialization failed");
    }
}

CurlGlobal::~CurlGlobal() {
    curl_global_cleanup();
}

}  // namespace verify::services
