#include "endpoints/json_rpc_endpoint.hpp"

#include <utility>

#include "dto/protocol_version.hpp"
#include "dto/tool_call_request.hpp"
#include "endpoints/discover_endpoint.hpp"
#include "endpoints/initialize_endpoint.hpp"
#include "endpoints/ping_endpoint.hpp"
#include "endpoints/tools_list_endpoint.hpp"

namespace verify::endpoints {
namespace {

bool is_modern(const dto::JsonRpcRequest& request) {
    return request.protocol_version == dto::kModernProtocolVersion;
}

dto::JsonRpcReply reply_with(const dto::JsonRpcRequest& request, json::Object result) {
    if (is_modern(request)) {
        result["resultType"] = "complete";
    }
    return dto::JsonRpcReply::result(request.id, std::move(result));
}

}  // namespace

JsonRpcEndpoint::JsonRpcEndpoint(
    const ReviewAnswerEndpoint& review_answer, const GetReviewEndpoint& get_review)
    : review_answer_(review_answer), get_review_(get_review) {}

std::optional<std::string> JsonRpcEndpoint::handle_frame(
    const std::string& frame, bool oversized) const {
    const dto::JsonRpcReply reply =
        oversized ? dto::JsonRpcReply::error(
                        nullptr, dto::kParseError, "Frame too large", dto::kHttpBadRequest)
                  : handle_text(frame);
    if (reply.body.is_null()) {
        return std::nullopt;
    }
    return boost::json::serialize(reply.body);
}

dto::JsonRpcReply JsonRpcEndpoint::handle_text(const std::string& frame) const {
    boost::system::error_code error;
    const json::Value message = boost::json::parse(frame, error);
    if (error) {
        return dto::JsonRpcReply::error(
            nullptr, dto::kParseError, "Parse error", dto::kHttpBadRequest);
    }
    try {
        return handle(message);
    } catch (...) {
        return dto::JsonRpcReply::error(
            json::member(message, "id"),
            dto::kInternalError,
            "Internal error",
            dto::kHttpInternalError);
    }
}

dto::JsonRpcReply JsonRpcEndpoint::handle(const json::Value& message) const {
    const dto::JsonRpcRequest request = dto::JsonRpcRequest::from_json(message);
    if (!request.is_well_formed()) {
        return dto::JsonRpcReply::error(
            request.id, dto::kInvalidRequest, "Invalid Request", dto::kHttpBadRequest);
    }
    if (!request.protocol_version.empty() &&
        !dto::is_supported_protocol_version(request.protocol_version)) {
        return dto::JsonRpcReply::unsupported_protocol_version(
            request.id, request.protocol_version);
    }
    if (!request.has_id) {
        if (request.method.starts_with("notifications/")) {
            return dto::JsonRpcReply::acknowledgement();
        }
        return dto::JsonRpcReply::error(
            request.id, dto::kInvalidRequest, "Request id required", dto::kHttpBadRequest);
    }
    if (!request.has_valid_id()) {
        return dto::JsonRpcReply::error(
            request.id, dto::kInvalidRequest, "Invalid request id", dto::kHttpBadRequest);
    }
    return route(request);
}

dto::JsonRpcReply JsonRpcEndpoint::route(const dto::JsonRpcRequest& request) const {
    const bool modern = is_modern(request);
    if (request.method == "initialize" && !modern) {
        return reply_with(request, InitializeEndpoint::handle(request.params));
    }
    if (request.method == "server/discover" && modern) {
        return reply_with(request, DiscoverEndpoint::handle());
    }
    if (request.method == "ping") {
        return reply_with(request, PingEndpoint::handle());
    }
    if (request.method == "tools/list") {
        return reply_with(request, ToolsListEndpoint::handle());
    }
    if (request.method == "tools/call") {
        return call_tool(request);
    }
    return dto::JsonRpcReply::error(
        request.id,
        dto::kMethodNotFound,
        "Method not found",
        modern ? dto::kHttpNotFound : dto::kHttpOk);
}

dto::JsonRpcReply JsonRpcEndpoint::call_tool(const dto::JsonRpcRequest& request) const {
    const dto::ToolCallRequest call = dto::ToolCallRequest::from_json(request.params);
    if (call.name == "get_review") {
        return reply_with(request, get_review_.handle(call.arguments));
    }
    if (call.name == "review_answer") {
        return reply_with(request, review_answer_.handle(call.arguments));
    }
    return dto::JsonRpcReply::error(request.id, dto::kInvalidParams, "Unknown tool");
}

}  // namespace verify::endpoints
