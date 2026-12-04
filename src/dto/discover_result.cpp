#include "dto/discover_result.hpp"

#include <utility>

#include "dto/protocol_version.hpp"
#include "dto/server_info.hpp"

namespace verify::dto {

json::Object DiscoverResult::to_json() {
    json::Object meta{{"io.modelcontextprotocol/serverInfo", ServerInfo::current().to_json()}};
    return {
        {"supportedVersions", supported_protocol_versions()},
        {"capabilities", json::Object{{"tools", json::Object{}}}},
        {"_meta", std::move(meta)},
        {"instructions", kServerInstructions},
    };
}

}  // namespace verify::dto
