#pragma once

#include <string>
#include <vector>

#include "json/access.hpp"
#include "models/review_input.hpp"

namespace verify::dto {

/// The arguments of the `review_answer` tool, as the schema of the tool describes them.
struct ReviewAnswerRequest {
    /// One earlier message; the role is still the text the client sent.
    struct ContextItem {
        std::string role;
        std::string content;
    };

    std::string question;
    std::string answer;
    std::vector<ContextItem> context;
    bool context_complete{true};
    std::string request_id;

    /// Checks the shape of `arguments`: the members, their kinds and the shape of the context
    /// items.
    /// @throws models::InvalidInput when `arguments` do not match the schema of the tool.
    [[nodiscard]] static ReviewAnswerRequest from_json(const json::Value& arguments);

    /// Turns the request into the domain input, which checks the roles and the size limits.
    /// @throws models::InvalidInput when a role is unknown or a limit is violated.
    [[nodiscard]] models::ReviewInput to_input() const;
};

}  // namespace verify::dto
