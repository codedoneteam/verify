#pragma once

#include <string>

#include "json/access.hpp"

namespace verify::dto {

/// The arguments of the `get_review` tool: the id of the job to look up.
struct GetReviewRequest {
    std::string job_id;

    /// @throws models::InvalidInput unless `arguments` is an object whose only member is the string
    ///         `job_id`.
    [[nodiscard]] static GetReviewRequest from_json(const json::Value& arguments);
};

}  // namespace verify::dto
