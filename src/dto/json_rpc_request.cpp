#include "dto/json_rpc_request.hpp"

#include "dto/protocol_version.hpp"

namespace verify::dto {

JsonRpcRequest JsonRpcRequest::from_json(const json::Value& message) {
    JsonRpcRequest request;
    request.is_object = message.is_object();
    request.jsonrpc = json::text_member(message, "jsonrpc");
    request.has_id = request.is_object && message.as_object().contains("id");
    request.id = json::member(message, "id");
    request.method = json::text_member(message, "method");
    request.params = json::member(message, "params");
    request.protocol_version =
        json::text_member(json::member(request.params, "_meta"), kProtocolVersionMetaKey);
    return request;
}

bool JsonRpcRequest::is_well_formed() const {
    return is_object && jsonrpc == "2.0" && !method.empty() &&
           (params.is_null() || params.is_object());
}

bool JsonRpcRequest::has_valid_id() const {
    return id.is_string() || id.is_int64() || id.is_uint64();
}

}  // namespace verify::dto
