#include "dto/tool_call_request.hpp"

namespace verify::dto {

ToolCallRequest ToolCallRequest::from_json(const json::Value& params) {
    return {
        .name = json::text_member(params, "name"),
        .arguments = json::member(params, "arguments"),
    };
}

}  // namespace verify::dto
