#pragma once

#include <string>

#include "json/access.hpp"

namespace verify::dto {


struct InitializeRequest {
    std::string protocol_version;


    [[nodiscard]] static InitializeRequest from_json(const json::Value& params);
};

}
