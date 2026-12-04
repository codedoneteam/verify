#include "dto/job_status_result.hpp"

#include <string_view>

#include "dto/tool_result.hpp"
#include "models/stage.hpp"

namespace verify::dto {
namespace {

/// How long a client should wait before it asks again.
constexpr int kRetryAfterSeconds = 10;

std::string_view state_name(models::JobState state) {
    switch (state) {
        case models::JobState::Pending:
            return "pending";
        case models::JobState::Completed:
            return "completed";
        case models::JobState::Failed:
            return "failed";
    }
    return "unknown";
}

}  // namespace

JobStatusResult JobStatusResult::from_status(const models::JobStatus& status) {
    return {
        .state = status.state,
        .job_id = status.job_id,
        .stage = std::string(models::stage_name(status.stage)),
        .final_answer = status.final_answer,
        .error_code = status.error_code,
        .error_message = status.error_message,
    };
}

json::Object JobStatusResult::to_json() const {
    json::Object data{
        {"status", state_name(state)},
        {"job_id", job_id},
        {"stage", stage},
    };
    switch (state) {
        case models::JobState::Pending:
            data["retry_after_seconds"] = kRetryAfterSeconds;
            break;
        case models::JobState::Completed:
            data["final_answer"] = final_answer;
            break;
        case models::JobState::Failed:
            data["error"] = json::Object{
                {"stage", stage},
                {"code", error_code},
                {"message", error_message},
            };
            break;
    }
    const bool completed = state == models::JobState::Completed;
    return ToolResult{
        .text = completed ? final_answer : boost::json::serialize(data),
        .is_error = state == models::JobState::Failed,
        .structured = data,
    }
        .to_json();
}

}  // namespace verify::dto
