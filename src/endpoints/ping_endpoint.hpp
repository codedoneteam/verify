#pragma once

#include "json/access.hpp"

namespace verify::endpoints {

/// The `ping` method: proves the server is alive.
struct PingEndpoint {
    [[nodiscard]] static json::Object handle();
};

}  // namespace verify::endpoints
