#include "endpoints/review_answer_endpoint.hpp"

#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>

#include "dto/job_status_result.hpp"
#include "dto/review_answer_request.hpp"
#include "dto/tool_result.hpp"
#include "models/job_rejection.hpp"
#include "models/job_status.hpp"

namespace verify::endpoints {
namespace {

std::string_view rejection_text(models::JobRejection rejection) {
    switch (rejection) {
        case models::JobRejection::AnotherReviewRunning:
            return "A review is already running. Do not start another paid review.";
        case models::JobRejection::RequestIdReused:
            return "request_id already used for different input";
    }
    return "Review rejected";
}

}  // namespace

ReviewAnswerEndpoint::ReviewAnswerEndpoint(services::JobStore& jobs) : jobs_(jobs) {}

json::Object ReviewAnswerEndpoint::handle(const json::Value& arguments) const {
    try {
        const dto::ReviewAnswerRequest request = dto::ReviewAnswerRequest::from_json(arguments);
        const services::StartResult started = jobs_.start(request.to_input());
        if (const auto* status = std::get_if<models::JobStatus>(&started)) {
            return dto::JobStatusResult::from_status(*status).to_json();
        }
        return dto::ToolResult::error(
                   std::string(rejection_text(std::get<models::JobRejection>(started))))
            .to_json();
    } catch (const std::runtime_error& error) {
        return dto::ToolResult::error(error.what()).to_json();
    } catch (...) {
        return dto::ToolResult::error("Review failed").to_json();
    }
}

}  // namespace verify::endpoints
