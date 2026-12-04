#include "dto/review_answer_request.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>
#include <utility>

#include "models/invalid_input.hpp"
#include "models/role.hpp"

namespace verify::dto {
namespace {

constexpr std::array<std::string_view, 5> kKnownArguments = {
    "question",
    "answer",
    "context",
    "context_complete",
    "request_id",
};

void reject_unknown_arguments(const json::Object& arguments) {
    for (const auto& entry : arguments) {
        const std::string_view name(entry.key());
        if (std::ranges::find(kKnownArguments, name) == kKnownArguments.end()) {
            throw models::InvalidInput("Unknown review argument");
        }
    }
}

bool is_context_item(const json::Value& item) {
    return item.is_object() && item.as_object().size() == 2 &&
           json::member(item, "role").is_string() && json::member(item, "content").is_string();
}

std::vector<ReviewAnswerRequest::ContextItem> read_context(const json::Array& items) {
    std::vector<ReviewAnswerRequest::ContextItem> context;
    context.reserve(items.size());
    for (const json::Value& item : items) {
        if (!is_context_item(item)) {
            throw models::InvalidInput("Invalid context item");
        }
        context.push_back({
            .role = json::text_member(item, "role"),
            .content = json::text_member(item, "content"),
        });
    }
    return context;
}

}  // namespace

ReviewAnswerRequest ReviewAnswerRequest::from_json(const json::Value& arguments) {
    if (!arguments.is_object() || !json::member(arguments, "question").is_string() ||
        !json::member(arguments, "answer").is_string()) {
        throw models::InvalidInput("question and answer must be strings");
    }
    const json::Object& members = arguments.as_object();
    reject_unknown_arguments(members);

    ReviewAnswerRequest request;
    request.question = json::text_member(arguments, "question");
    request.answer = json::text_member(arguments, "answer");
    const json::Value* context = members.if_contains("context");
    if (context != nullptr && !context->is_array()) {
        throw models::InvalidInput("context must be an array");
    }
    if (const json::Value* complete = members.if_contains("context_complete")) {
        if (!complete->is_bool()) {
            throw models::InvalidInput("context_complete must be boolean");
        }
        request.context_complete = complete->as_bool();
    }
    if (const json::Value* id = members.if_contains("request_id")) {
        if (!id->is_string()) {
            throw models::InvalidInput("request_id must be a string");
        }
        request.request_id = json::text(*id);
    }
    if (context != nullptr) {
        request.context = read_context(context->as_array());
    }
    return request;
}

models::ReviewInput ReviewAnswerRequest::to_input() const {
    std::vector<models::ContextMessage> messages;
    messages.reserve(context.size());
    for (const ContextItem& item : context) {
        const std::optional<models::Role> role = models::parse_role(item.role);
        if (!role) {
            throw models::InvalidInput("Invalid context role or content");
        }
        messages.push_back({.role = *role, .content = item.content});
    }
    return {question, answer, std::move(messages), context_complete, request_id};
}

}  // namespace verify::dto
