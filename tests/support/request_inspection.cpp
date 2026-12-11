#include "support/request_inspection.hpp"

#include "support/json_builders.hpp"

namespace verify::test_support {

json::Value body_of(const services::PostRequest& request) {
    return parse(request.body);
}

json::Value fable_input_of(const services::PostRequest& request) {
    const json::Value body = body_of(request);
    const json::Value& message = json::items(json::member(body, "messages")).at(0);
    return parse(json::text_member(message, "content"));
}

json::Value responses_input_of(const services::PostRequest& request) {
    return parse(json::text_member(body_of(request), "input"));
}

std::string header_value(const services::PostRequest& request, std::string_view name) {
    const std::string prefix = std::string(name) + ": ";
    for (const std::string& header : request.headers) {
        if (header.starts_with(prefix)) {
            return header.substr(prefix.size());
        }
    }
    return {};
}

}  // namespace verify::test_support
