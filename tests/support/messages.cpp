#include "support/messages.hpp"

#include <utility>

namespace verify::test_support {

json::Object valid_review_arguments() {
    return {{"question", "Question"}, {"answer", "Nine planets"}};
}

json::Value tool_call(std::string_view name, json::Value arguments, int id) {
    return json::Object{
        {"jsonrpc", "2.0"},
        {"id", id},
        {"method", "tools/call"},
        {"params", json::Object{{"name", name}, {"arguments", std::move(arguments)}}},
    };
}

}  // namespace verify::test_support
