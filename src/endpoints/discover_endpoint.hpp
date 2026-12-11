#pragma once

#include "json/access.hpp"

namespace verify::endpoints {


struct DiscoverEndpoint {
    [[nodiscard]] static json::Object handle();
};

}
