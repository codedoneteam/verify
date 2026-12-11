#pragma once

#include "json/access.hpp"

namespace verify::endpoints {


struct ToolsListEndpoint {
    [[nodiscard]] static json::Object handle();
};

}
