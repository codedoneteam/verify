#pragma once

#include <string>
#include <vector>

#include "json/access.hpp"
#include "models/review_input.hpp"

namespace verify::dto {


struct ReviewAnswerRequest {

    struct ContextItem {
        std::string role;
        std::string content;
    };

    std::string question;
    std::string answer;
    std::vector<ContextItem> context;
    bool context_complete{true};
    std::string request_id;




    [[nodiscard]] static ReviewAnswerRequest from_json(const json::Value& arguments);



    [[nodiscard]] models::ReviewInput to_input() const;
};

}
