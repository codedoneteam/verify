#pragma once

#include "json/access.hpp"

namespace verify::endpoints {


struct PingEndpoint {
    [[nodiscard]] static json::Object handle();
};

}
