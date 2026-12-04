#pragma once

#include <string_view>

#include "json/access.hpp"

namespace verify::dto {

/// HTTP statuses for transports that map JSON-RPC onto HTTP. The STDIO transport ignores them.
inline constexpr int kHttpOk = 200;
inline constexpr int kHttpAccepted = 202;
inline constexpr int kHttpBadRequest = 400;
inline constexpr int kHttpNotFound = 404;
inline constexpr int kHttpInternalError = 500;

/// JSON-RPC and MCP error codes.
inline constexpr int kParseError = -32700;
inline constexpr int kInvalidRequest = -32600;
inline constexpr int kMethodNotFound = -32601;
inline constexpr int kInvalidParams = -32602;
inline constexpr int kInternalError = -32603;
inline constexpr int kUnsupportedProtocolVersion = -32022;

/// The answer to one JSON-RPC message.
struct JsonRpcReply {
    int http_status{kHttpOk};
    json::Value body;  ///< Null when nothing is to be sent: a notification gets no answer.

    /// A successful answer carrying `payload` as its result.
    [[nodiscard]] static JsonRpcReply result(const json::Value& id, json::Object payload);

    /// An error answer. `id` is echoed as the client sent it, even when it is null.
    [[nodiscard]] static JsonRpcReply error(
        const json::Value& id, int code, std::string_view message, int http_status = kHttpOk);

    /// The answer to a request that names a protocol version this server does not speak.
    [[nodiscard]] static JsonRpcReply unsupported_protocol_version(
        const json::Value& id, std::string_view requested);

    /// The empty answer to a notification.
    [[nodiscard]] static JsonRpcReply acknowledgement();
};

}  // namespace verify::dto
