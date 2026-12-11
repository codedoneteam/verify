#pragma once

#include <string>

#include "json/access.hpp"

namespace verify::dto {


struct GetReviewRequest {
    std::string job_id;



    [[nodiscard]] static GetReviewRequest from_json(const json::Value& arguments);
};

}
