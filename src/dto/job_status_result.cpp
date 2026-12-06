#include "dto/job_status_result.hpp"

#include <string_view>

#include "dto/tool_result.hpp"
#include "models/stage.hpp"

namespace verify::dto {
namespace {

/// The server waits in get_review, so the client can call it immediately.
constexpr int kRetryAfterSeconds = 0;

constexpr std::string_view kPendingMessage =
    "Сразу вызовите get_review с этим job_id в той же реплике. Сервер ждёт результат внутри "
    "вызова. Продолжайте, пока status не станет completed или failed. "
    "Не запускайте review_answer повторно. Если платформа прервёт вызовы, сообщите этап и "
    "job_id. Команда `???` продолжает получение результата той же задачи через get_review.";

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
        .elapsed = status.elapsed,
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
            data["elapsed_seconds"] = elapsed.count();
            data["message"] = std::string(kPendingMessage);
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
