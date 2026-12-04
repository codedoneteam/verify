#include "services/provider_records.hpp"

#include <string>

#include "services/read_usage.hpp"

namespace verify::services {
namespace {

/// Why the provider stopped, as each of the two says it.
std::string stop_reason(models::Provider provider, const json::Value& response) {
    if (provider == models::Provider::Claude) {
        return json::text_member(response, "stop_reason");
    }
    std::string reason = json::text_member(response, "status");
    const std::string detail =
        json::text_member(json::member(response, "incomplete_details"), "reason");
    if (!detail.empty()) {
        reason += ": " + detail;
    }
    return reason;
}

ProviderRecord record_of(const PostRequest& request, std::chrono::milliseconds elapsed) {
    ProviderRecord record;
    record.provider = request.provider;
    record.stage = request.stage;
    record.elapsed = elapsed;
    return record;
}

}  // namespace

ProviderRecord success_record(
    const PostRequest& request,
    long status,
    std::string_view request_id,
    std::chrono::milliseconds elapsed,
    const json::Value& response) {
    ProviderRecord record = record_of(request, elapsed);
    record.status = static_cast<int>(status);
    record.request_id = std::string(request_id);
    record.reason = stop_reason(request.provider, response);
    record.usage = read_usage(json::member(response, "usage"));
    return record;
}

ProviderRecord failure_record(
    const PostRequest& request, std::chrono::milliseconds elapsed, const UpstreamError& error) {
    ProviderRecord record = record_of(request, elapsed);
    record.status = error.http_status;
    record.code = error.code;
    record.error_type = error.provider_error_type;
    record.reason =
        error.provider_message.empty() ? std::string(error.what()) : error.provider_message;
    record.request_id = error.request_id;
    record.usage = error.usage;
    record.usage_is_partial = request.provider == models::Provider::Claude && !error.usage.empty();
    return record;
}

}  // namespace verify::services
