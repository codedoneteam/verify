#pragma once

#include <optional>
#include <string>

#include "dto/json_rpc_reply.hpp"
#include "dto/json_rpc_request.hpp"
#include "endpoints/get_review_endpoint.hpp"
#include "endpoints/review_answer_endpoint.hpp"
#include "json/access.hpp"

namespace verify::endpoints {

/// The front door of the MCP server: validates JSON-RPC messages, checks the protocol version and
/// routes each method to its endpoint. It speaks two generations of the protocol: legacy clients
/// negotiate the version with `initialize`, modern ones name it in every request.
///
/// Keeps references to the tool endpoints, which must outlive it.
class JsonRpcEndpoint {
public:
    JsonRpcEndpoint(const ReviewAnswerEndpoint& review_answer, const GetReviewEndpoint& get_review);

    /// Handles one frame of the transport and returns the line to send back, if any. An oversized
    /// frame is answered with an error without being read.
    [[nodiscard]] std::optional<std::string> handle_frame(
        const std::string& frame, bool oversized) const;

    /// Handles one parsed message. Throws only for a defect of the server itself.
    [[nodiscard]] dto::JsonRpcReply handle(const json::Value& message) const;

private:
    [[nodiscard]] dto::JsonRpcReply handle_text(const std::string& frame) const;
    [[nodiscard]] dto::JsonRpcReply route(const dto::JsonRpcRequest& request) const;
    [[nodiscard]] dto::JsonRpcReply call_tool(const dto::JsonRpcRequest& request) const;

    const ReviewAnswerEndpoint& review_answer_;
    const GetReviewEndpoint& get_review_;
};

}  // namespace verify::endpoints
