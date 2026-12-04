#include "dto/json_rpc_reply.hpp"

#include <string>
#include <utility>

#include "dto/protocol_version.hpp"

namespace verify::dto {

JsonRpcReply JsonRpcReply::result(const json::Value& id, json::Object payload) {
    return {
        .http_status = kHttpOk,
        .body = json::Object{{"jsonrpc", "2.0"}, {"id", id}, {"result", std::move(payload)}},
    };
}

JsonRpcReply JsonRpcReply::error(
    const json::Value& id, int code, std::string_view message, int http_status) {
    return {
        .http_status = http_status,
        .body =
            json::Object{
                {"jsonrpc", "2.0"},
                {"id", id},
                {"error", json::Object{{"code", code}, {"message", message}}},
            },
    };
}

JsonRpcReply JsonRpcReply::unsupported_protocol_version(
    const json::Value& id, std::string_view requested) {
    json::Object data{
        {"supported", supported_protocol_versions()},
        {"requested", std::string(requested)},
    };
    json::Object error{
        {"code", kUnsupportedProtocolVersion},
        {"message", "Unsupported protocol version"},
        {"data", std::move(data)},
    };
    return {
        .http_status = kHttpBadRequest,
        .body =
            json::Object{
                {"jsonrpc", "2.0"},
                {"id", id},
                {"error", std::move(error)},
            },
    };
}

JsonRpcReply JsonRpcReply::acknowledgement() {
    return {.http_status = kHttpAccepted, .body = nullptr};
}

}  // namespace verify::dto
