#include "dto/get_review_request.hpp"

#include "models/invalid_input.hpp"

namespace verify::dto {

GetReviewRequest GetReviewRequest::from_json(const json::Value& arguments) {
    if (!arguments.is_object() || arguments.as_object().size() != 1 ||
        !json::member(arguments, "job_id").is_string()) {
        throw models::InvalidInput("job_id must be a string");
    }
    return {.job_id = json::text_member(arguments, "job_id")};
}

}  // namespace verify::dto
