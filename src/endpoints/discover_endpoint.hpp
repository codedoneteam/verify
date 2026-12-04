#pragma once

#include "json/access.hpp"

namespace verify::endpoints {

/// The `server/discover` method of modern clients: what the server is and which versions it speaks.
struct DiscoverEndpoint {
    [[nodiscard]] static json::Object handle();
};

}  // namespace verify::endpoints
