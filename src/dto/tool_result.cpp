#include "dto/tool_result.hpp"

#include <utility>

namespace verify::dto {

ToolResult ToolResult::error(std::string text) {
    return {.text = std::move(text), .is_error = true, .structured = std::nullopt};
}

json::Object ToolResult::to_json() const {
    json::Object result{
        {"content", json::Array{json::Object{{"type", "text"}, {"text", text}}}},
        {"isError", is_error},
    };
    if (structured) {
        result["structuredContent"] = *structured;
    }
    return result;
}

}  // namespace verify::dto
