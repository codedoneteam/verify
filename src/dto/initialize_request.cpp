#include "dto/initialize_request.hpp"

namespace verify::dto {

InitializeRequest InitializeRequest::from_json(const json::Value& params) {
    return {.protocol_version = json::text_member(params, "protocolVersion")};
}

}  // namespace verify::dto
