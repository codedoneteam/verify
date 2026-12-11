#pragma once

#include <optional>
#include <string>

#include "dto/json_rpc_reply.hpp"
#include "dto/json_rpc_request.hpp"
#include "endpoints/get_review_endpoint.hpp"
#include "endpoints/review_answer_endpoint.hpp"
#include "json/access.hpp"

namespace verify::endpoints {






class JsonRpcEndpoint {
public:
    JsonRpcEndpoint(const ReviewAnswerEndpoint& review_answer, const GetReviewEndpoint& get_review);



    [[nodiscard]] std::optional<std::string> handle_frame(
        const std::string& frame, bool oversized) const;


    [[nodiscard]] dto::JsonRpcReply handle(const json::Value& message) const;

private:
    [[nodiscard]] dto::JsonRpcReply handle_text(const std::string& frame) const;
    [[nodiscard]] dto::JsonRpcReply route(const dto::JsonRpcRequest& request) const;
    [[nodiscard]] dto::JsonRpcReply call_tool(const dto::JsonRpcRequest& request) const;

    const ReviewAnswerEndpoint& review_answer_;
    const GetReviewEndpoint& get_review_;
};

}
