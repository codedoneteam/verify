#include "support/tool_results.hpp"

namespace verify::test_support {

std::string result_text(const json::Value& tool_result) {
    const json::Array& content = json::items(json::member(tool_result, "content"));
    return content.empty() ? std::string{} : json::text_member(content.front(), "text");
}

json::Value structured_content(const json::Value& tool_result) {
    return json::member(tool_result, "structuredContent");
}

bool is_error(const json::Value& tool_result) {
    const json::Value& flag = json::member(tool_result, "isError");
    return flag.is_bool() && flag.as_bool();
}

}  // namespace verify::test_support
