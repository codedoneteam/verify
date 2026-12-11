#pragma once

#include <string>

#include "json/access.hpp"

namespace verify::dto {


struct ToolCallRequest {
    std::string name;
    json::Value arguments;


    [[nodiscard]] static ToolCallRequest from_json(const json::Value& params);
};

}
