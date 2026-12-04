#include "endpoints/get_review_endpoint.hpp"

#include <optional>
#include <string>

#include "dto/get_review_request.hpp"
#include "dto/job_status_result.hpp"
#include "dto/tool_result.hpp"
#include "models/invalid_input.hpp"
#include "models/job_status.hpp"

namespace verify::endpoints {

GetReviewEndpoint::GetReviewEndpoint(services::JobStore& jobs) : jobs_(jobs) {}

json::Object GetReviewEndpoint::handle(const json::Value& arguments) const {
    std::string job_id;
    try {
        job_id = dto::GetReviewRequest::from_json(arguments).job_id;
    } catch (const models::InvalidInput& error) {
        return dto::ToolResult::error(error.what()).to_json();
    }
    const std::optional<models::JobStatus> status = jobs_.poll(job_id);
    if (!status) {
        return dto::ToolResult::error(
                   "Unknown or expired job ID; do not start a new paid review automatically")
            .to_json();
    }
    return dto::JobStatusResult::from_status(*status).to_json();
}

}  // namespace verify::endpoints
