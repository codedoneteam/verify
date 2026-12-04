#include "services/http_post.hpp"

#include <cstddef>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>

#include <curl/curl.h>

#include "services/sse_decoder.hpp"
#include "services/upstream_error.hpp"

namespace verify::services {
namespace {

constexpr long kConnectTimeoutSeconds = 10;
/// Bounds memory: a response larger than this fails instead of being buffered.
constexpr std::size_t kMaxResponseBytes = std::size_t{128} * 1024 * 1024;
constexpr std::string_view kAcceptHeader = "Accept: text/event-stream, application/json";

using EasyHandle = std::unique_ptr<CURL, decltype(&curl_easy_cleanup)>;
using HeaderList = std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)>;

// The signature is the one libcurl expects of a write callback, hence the plain `char*`.
std::size_t append_to_body(
    char* data,  // NOLINT(misc-const-correctness)
    std::size_t size,
    std::size_t count,
    void* body) noexcept {
    try {
        auto* text = static_cast<std::string*>(body);
        const std::size_t length = size * count;
        if (length > kMaxResponseBytes - text->size()) {
            return 0;
        }
        text->append(data, length);
        return length;
    } catch (...) {
        return 0;
    }
}

HeaderList make_header_list(const Headers& headers) {
    HeaderList list(nullptr, curl_slist_free_all);
    const auto append = [&list](const std::string& header) {
        // curl_slist_append returns the head of the extended list, which already owns the old
        // nodes: the list lets go of its head first and takes the new one back.
        curl_slist* const head = list.release();
        curl_slist* const extended = curl_slist_append(head, header.c_str());
        if (extended == nullptr) {
            curl_slist_free_all(head);
            throw std::bad_alloc();
        }
        list.reset(extended);
    };
    for (const std::string& header : headers) {
        append(header);
    }
    append(std::string(kAcceptHeader));
    return list;
}

EasyHandle make_handle() {
    EasyHandle handle(curl_easy_init(), curl_easy_cleanup);
    if (!handle) {
        throw std::runtime_error("HTTP initialization failed");
    }
    return handle;
}

void configure(
    CURL* handle,
    const PostRequest& request,
    curl_slist* headers,  // NOLINT(misc-const-correctness): CURLOPT_HTTPHEADER takes it mutable
    std::string& response) {
    curl_easy_setopt(handle, CURLOPT_URL, request.url.c_str());
    curl_easy_setopt(handle, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(handle, CURLOPT_POST, 1L);
    curl_easy_setopt(handle, CURLOPT_POSTFIELDS, request.body.data());
    curl_easy_setopt(
        handle, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(request.body.size()));
    curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, append_to_body);
    curl_easy_setopt(handle, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(handle, CURLOPT_CONNECTTIMEOUT, kConnectTimeoutSeconds);
    curl_easy_setopt(handle, CURLOPT_TIMEOUT, static_cast<long>(request.timeout.count()));
    curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
    // The credentials stay with the provider: verify TLS, speak only HTTPS, follow no redirect and
    // ignore any proxy configured in the environment.
    curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(handle, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(handle, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(handle, CURLOPT_PROTOCOLS_STR, "https");
    curl_easy_setopt(handle, CURLOPT_PROXY, "");
}

void perform(CURL* handle, models::Provider provider) {
    const std::string name(models::provider_name(provider));
    if (const CURLcode code = curl_easy_perform(handle); code != CURLE_OK) {
        throw UpstreamError(
            code == CURLE_OPERATION_TIMEDOUT ? "TIMEOUT" : "HTTP_TRANSPORT",
            name + " transport error: " + curl_easy_strerror(code));
    }
    long status = 0;
    curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &status);
    if (status < 200 || status >= 300) {
        throw UpstreamError(
            "HTTP_" + std::to_string(status), name + " HTTP " + std::to_string(status));
    }
}

bool is_event_stream(CURL* handle) {
    char* content_type = nullptr;  // NOLINT(misc-const-correctness): libcurl fills in a `char*`
    curl_easy_getinfo(handle, CURLINFO_CONTENT_TYPE, &content_type);
    return content_type != nullptr &&
           std::string_view(content_type).find("text/event-stream") != std::string_view::npos;
}

json::Value decode_body(models::Provider provider, bool event_stream, const std::string& body) {
    const std::string name(models::provider_name(provider));
    if (event_stream) {
        try {
            return decode_sse(provider, body);
        } catch (const UpstreamError&) {
            throw;
        } catch (...) {
            throw UpstreamError("INVALID_STREAM", name + " invalid or incomplete event stream");
        }
    }
    boost::system::error_code error;
    json::Value parsed = boost::json::parse(body, error);
    if (error || !parsed.is_object()) {
        throw UpstreamError("INVALID_RESPONSE", name + " invalid JSON response");
    }
    return parsed;
}

}  // namespace

json::Value http_post(const PostRequest& request) {
    const EasyHandle handle = make_handle();
    const HeaderList headers = make_header_list(request.headers);
    std::string body;
    configure(handle.get(), request, headers.get(), body);
    perform(handle.get(), request.provider);
    return decode_body(request.provider, is_event_stream(handle.get()), body);
}

}  // namespace verify::services
