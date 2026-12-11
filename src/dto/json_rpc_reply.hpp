#pragma once

#include <string_view>

#include "json/access.hpp"

namespace verify::dto {


inline constexpr int kHttpOk = 200;
inline constexpr int kHttpAccepted = 202;
inline constexpr int kHttpBadRequest = 400;
inline constexpr int kHttpNotFound = 404;
inline constexpr int kHttpInternalError = 500;


inline constexpr int kParseError = -32700;
inline constexpr int kInvalidRequest = -32600;
inline constexpr int kMethodNotFound = -32601;
inline constexpr int kInvalidParams = -32602;
inline constexpr int kInternalError = -32603;
inline constexpr int kUnsupportedProtocolVersion = -32022;


struct JsonRpcReply {
    int http_status{kHttpOk};
    json::Value body;


    [[nodiscard]] static JsonRpcReply result(const json::Value& id, json::Object payload);


    [[nodiscard]] static JsonRpcReply error(
        const json::Value& id, int code, std::string_view message, int http_status = kHttpOk);


    [[nodiscard]] static JsonRpcReply unsupported_protocol_version(
        const json::Value& id, std::string_view requested);


    [[nodiscard]] static JsonRpcReply acknowledgement();
};

}
