#pragma once

#include <optional>
#include <string>

#include "json/access.hpp"

namespace verify::dto {

/// The result of a tool call: text for the user, an error flag and optional structured data.
struct ToolResult {
    std::string text;
    bool is_error{false};
    std::optional<json::Object> structured;

    /// A result that tells the client that its call failed, with `text` as the reason.
    [[nodiscard]] static ToolResult error(std::string text);

    [[nodiscard]] json::Object to_json() const;
};

}  // namespace verify::dto
