#include "services/read_usage.hpp"

namespace verify::services {

models::Usage read_usage(const json::Value& usage) {
    return {
        .input_tokens = json::unsigned_number(json::member(usage, "input_tokens")),
        .output_tokens = json::unsigned_number(json::member(usage, "output_tokens")),
        .web_searches = json::unsigned_number(
            json::member(json::member(usage, "server_tool_use"), "web_search_requests")),
    };
}

}  // namespace verify::services
