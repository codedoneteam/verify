#pragma once

#include <string>
#include <string_view>

#include "json/access.hpp"

namespace verify::dto {

/// Told to every client in `initialize` and in discovery: how to use the tools.
inline constexpr std::string_view kServerInstructions =
    "Call review_answer only on explicit request such as ???. Pass original question, answer with "
    "links and only necessary earlier context (exclude current answer from context). Use stable "
    "request_id if available. If pending, call get_review with the same job_id until complete. "
    "Show only corrected result. Paid external APIs.";

/// Who answers: the name and version a client sees in `initialize` and in discovery.
struct ServerInfo {
    std::string name;
    std::string version;

    /// The identity of this server.
    [[nodiscard]] static ServerInfo current();

    [[nodiscard]] json::Object to_json() const;
};

}  // namespace verify::dto
