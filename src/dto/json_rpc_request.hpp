#pragma once

#include <string>

#include "json/access.hpp"

namespace verify::dto {


struct JsonRpcRequest {
    bool is_object{false};
    std::string jsonrpc;
    bool has_id{false};
    json::Value id;
    std::string method;
    json::Value params;
    std::string protocol_version;


    [[nodiscard]] static JsonRpcRequest from_json(const json::Value& message);


    [[nodiscard]] bool is_well_formed() const;


    [[nodiscard]] bool has_valid_id() const;
};

}
