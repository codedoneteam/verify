#include "models/review_input.hpp"

#include <string_view>
#include <utility>

#include "models/invalid_input.hpp"
#include "text/blank.hpp"

namespace verify::models {
namespace {

bool is_valid_text(std::string_view text) {
    return !text::is_blank(text) && text.size() <= kMaxTextBytes;
}

/// A message that repeats the answer would send it twice to a paid model: the answer has a field
/// of its own.
bool repeats_answer(const ContextMessage& message, std::string_view answer) {
    if (message.role != Role::Assistant) {
        return false;
    }
    return message.content == answer || (answer.size() >= kMinEchoCheckBytes &&
                                         message.content.find(answer) != std::string::npos);
}

void check_context(const std::vector<ContextMessage>& context, std::string_view answer) {
    std::size_t total_bytes = 0;
    for (const ContextMessage& message : context) {
        if (!is_valid_text(message.content)) {
            throw InvalidInput("Invalid context role or content");
        }
        if (repeats_answer(message, answer)) {
            throw InvalidInput("Exclude current answer from context: it has its own field");
        }
        total_bytes += message.content.size();
        if (total_bytes > kMaxContextBytes) {
            throw InvalidInput(
                "Context exceeds " + std::to_string(kMaxContextBytes) + " UTF-8 bytes");
        }
    }
}

}  // namespace

ReviewInput::ReviewInput(
    std::string question,
    std::string answer,
    std::vector<ContextMessage> context,
    bool context_complete,
    std::string request_id)
    : question_(std::move(question)),
      answer_(std::move(answer)),
      context_(std::move(context)),
      context_complete_(context_complete),
      request_id_(std::move(request_id)) {
    if (!is_valid_text(question_) || !is_valid_text(answer_)) {
        throw InvalidInput(
            "question and answer must contain 1–" + std::to_string(kMaxTextBytes) +
            " UTF-8 bytes each");
    }
    if (context_.size() > kMaxContextMessages || request_id_.size() > kMaxRequestIdBytes) {
        throw InvalidInput("Context or request_id too large");
    }
    check_context(context_, answer_);
}

bool ReviewInput::same_content(const ReviewInput& other) const {
    return question_ == other.question_ && answer_ == other.answer_ && context_ == other.context_ &&
           context_complete_ == other.context_complete_;
}

}  // namespace verify::models
