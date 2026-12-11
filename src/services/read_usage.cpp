#include "services/read_usage.hpp"

namespace verify::services {

models::Usage read_usage(const json::Value& usage, models::Provider provider) {
    if (provider == models::Provider::Gemini) {
        return {
            .input_tokens = json::unsigned_number(json::member(usage, "promptTokenCount")),
            .output_tokens = json::unsigned_number(json::member(usage, "candidatesTokenCount")) +
                json::unsigned_number(json::member(usage, "thoughtsTokenCount")),
        };
    }
    const std::string_view search_counter =
        provider == models::Provider::DeepSeek ? "tool_search" : "web_search_requests";
    return {
        .input_tokens = json::unsigned_number(json::member(usage, "input_tokens")),
        .output_tokens = json::unsigned_number(json::member(usage, "output_tokens")),
        .web_searches = json::unsigned_number(
            json::member(json::member(usage, "server_tool_use"), search_counter)),
    };
}

}
