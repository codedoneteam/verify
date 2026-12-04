#include "dto/initialize_result.hpp"

#include "dto/server_info.hpp"

namespace verify::dto {

json::Object InitializeResult::to_json() const {
    return {
        {"protocolVersion", protocol_version},
        {"capabilities", json::Object{{"tools", json::Object{}}}},
        {"serverInfo", ServerInfo::current().to_json()},
        {"instructions", kServerInstructions},
    };
}

}  // namespace verify::dto
