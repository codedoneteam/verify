#include "dto/server_info.hpp"

#include "version.hpp"

namespace verify::dto {

ServerInfo ServerInfo::current() {
    return {.name = "Verify", .version = std::string(kVersion)};
}

json::Object ServerInfo::to_json() const {
    return {{"name", name}, {"version", version}};
}

}  // namespace verify::dto
