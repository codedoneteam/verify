#include "services/url_validator.hpp"

#include <cstddef>
#include <memory>
#include <string>

#include <curl/curl.h>

namespace verify::services {
namespace {

constexpr std::size_t kMaxUrlBytes = 8192;
constexpr std::string_view kForbiddenCharacters = " \t\r\n<>\\\"";

bool has_host(const std::string& url) {
    const std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> parsed(curl_url(), curl_url_cleanup);
    if (!parsed ||
        curl_url_set(parsed.get(), CURLUPART_URL, url.c_str(), CURLU_DISALLOW_USER) != CURLUE_OK) {
        return false;
    }
    char* host = nullptr;
    const CURLUcode status = curl_url_get(parsed.get(), CURLUPART_HOST, &host, 0);
    const bool found = status == CURLUE_OK && host != nullptr && *host != '\0';
    curl_free(host);
    return found;
}

}  // namespace

bool is_valid_http_url(std::string_view url) {
    if (url.size() > kMaxUrlBytes) {
        return false;
    }
    if (!url.starts_with("https://") && !url.starts_with("http://")) {
        return false;
    }
    if (url.find_first_of(kForbiddenCharacters) != std::string_view::npos) {
        return false;
    }
    return has_host(std::string(url));
}

}  // namespace verify::services
