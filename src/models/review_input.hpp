#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "models/context_message.hpp"

namespace verify::models {

inline constexpr std::size_t kMaxTextBytes = 200000;
inline constexpr std::size_t kMaxContextMessages = 100;
inline constexpr std::size_t kMaxContextBytes = 400000;
inline constexpr std::size_t kMaxRequestIdBytes = 128;
/// Shorter answers count as repeated only when a message equals them exactly.
inline constexpr std::size_t kMinEchoCheckBytes = 80;

/// The question and answer to review, with the earlier messages the question may depend on.
///
/// Every constructed object respects the size limits, and no assistant message of the context
/// repeats the answer, which has a field of its own.
class ReviewInput {
public:
    /// @throws InvalidInput when a size limit is exceeded or the context repeats the answer.
    ReviewInput(
        std::string question,
        std::string answer,
        std::vector<ContextMessage> context,
        bool context_complete,
        std::string request_id);

    [[nodiscard]] const std::string& question() const noexcept { return question_; }
    [[nodiscard]] const std::string& answer() const noexcept { return answer_; }
    [[nodiscard]] const std::vector<ContextMessage>& context() const noexcept { return context_; }
    [[nodiscard]] bool context_complete() const noexcept { return context_complete_; }
    [[nodiscard]] const std::string& request_id() const noexcept { return request_id_; }

    /// True when both inputs ask for the same review: everything except `request_id` is equal.
    [[nodiscard]] bool same_content(const ReviewInput& other) const;

private:
    std::string question_;
    std::string answer_;
    std::vector<ContextMessage> context_;
    bool context_complete_;
    std::string request_id_;
};

}  // namespace verify::models
