#include "services/http_post.hpp"

#include <chrono>
#include <cstddef>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <curl/curl.h>

#include "services/http_error.hpp"
#include "services/provider_records.hpp"
#include "services/request_id.hpp"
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

// The signature is the one libcurl expects of a header callback, hence the plain `char*`.
std::size_t note_header(
    char* line,  // NOLINT(misc-const-correctness)
    std::size_t size,
    std::size_t count,
    void* request_id) noexcept {
    const std::size_t length = size * count;
    try {
        if (std::string id = request_id_of_header(std::string_view(line, length)); !id.empty()) {
            *static_cast<std::string*>(request_id) = std::move(id);
        }
    } catch (...) {  // NOLINT(bugprone-empty-catch): the id is only for the log
        // A header that cannot be read must not fail the request.
    }
    return length;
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
    std::string& response,
    std::string& request_id) {
    curl_easy_setopt(handle, CURLOPT_URL, request.url.c_str());
    curl_easy_setopt(handle, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(handle, CURLOPT_POST, 1L);
    curl_easy_setopt(handle, CURLOPT_POSTFIELDS, request.body.data());
    curl_easy_setopt(
        handle, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(request.body.size()));
    curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, append_to_body);
    curl_easy_setopt(handle, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(handle, CURLOPT_HEADERFUNCTION, note_header);
    curl_easy_setopt(handle, CURLOPT_HEADERDATA, &request_id);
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

/// The HTTP status of the answer; 0 while none has begun.
long response_status(CURL* handle) {
    long status = 0;
    curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &status);
    return status;
}

/// The failure of a transfer that libcurl gave up on. An answer that had begun keeps its status: a
/// stream that is cut off was accepted, and probably billed, which a status of 0 would hide.
UpstreamError transport_failure(CURL* handle, models::Provider provider, CURLcode code) {
    UpstreamError error(
        code == CURLE_OPERATION_TIMEDOUT ? "TIMEOUT" : "HTTP_TRANSPORT",
        std::string(models::provider_name(provider)) +
            " transport error: " + curl_easy_strerror(code));
    error.http_status = static_cast<int>(response_status(handle));
    return error;
}

/// Runs the request, which leaves what the server sent in `body`, and returns the HTTP status once
/// it is a success.
long perform(CURL* handle, models::Provider provider, const std::string& body) {
    if (const CURLcode code = curl_easy_perform(handle); code != CURLE_OK) {
        throw transport_failure(handle, provider, code);
    }
    const long status = response_status(handle);
    if (status < 200 || status >= 300) {
        throw http_error(provider, status, body);
    }
    return status;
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

json::Value http_post_with_log(const PostRequest& request, const ProviderLog& log) {
    const auto started = std::chrono::steady_clock::now();
    const auto elapsed = [&started] {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started);
    };
    const EasyHandle handle = make_handle();
    const HeaderList headers = make_header_list(request.headers);
    std::string body;
    std::string request_id;
    configure(handle.get(), request, headers.get(), body, request_id);
    long status = 0;
    try {
        status = perform(handle.get(), request.provider, body);
        json::Value response = decode_body(request.provider, is_event_stream(handle.get()), body);
        log.write(success_record(request, status, request_id, elapsed(), response));
        return response;
    } catch (UpstreamError& error) {
        // A failure that was not raised from the answer itself, such as a broken stream, still
        // belongs to an answer that had a status and an id.
        if (error.http_status == 0) {
            error.http_status = static_cast<int>(status);
        }
        if (error.request_id.empty()) {
            error.request_id = request_id;
        }
        // A stream that broke off or ended in an error was billed for what it had produced.
        if (error.usage.empty() && is_event_stream(handle.get())) {
            error.usage = stream_usage(request.provider, body);
        }
        log.write(failure_record(request, elapsed(), error));
        throw;
    }
}

json::Value http_post(const PostRequest& request) {
    return http_post_with_log(request, ProviderLog());
}

}  // namespace verify::services
