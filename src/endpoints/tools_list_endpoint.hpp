#pragma once

#include "json/access.hpp"

namespace verify::endpoints {

/// The `tools/list` method: describes the tools. It never calls a model, so discovery is free.
struct ToolsListEndpoint {
    [[nodiscard]] static json::Object handle();
};

}  // namespace verify::endpoints
