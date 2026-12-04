#include "endpoints/initialize_endpoint.hpp"

#include <string>
#include <string_view>

#include "dto/initialize_request.hpp"
#include "dto/initialize_result.hpp"
#include "dto/protocol_version.hpp"

namespace verify::endpoints {

json::Object InitializeEndpoint::handle(const json::Value& params) {
    const dto::InitializeRequest request = dto::InitializeRequest::from_json(params);
    const std::string_view version = dto::is_legacy_protocol_version(request.protocol_version)
                                         ? std::string_view(request.protocol_version)
                                         : dto::kDefaultLegacyProtocolVersion;
    return dto::InitializeResult{.protocol_version = std::string(version)}.to_json();
}

}  // namespace verify::endpoints
