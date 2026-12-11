#pragma once

#include "json/access.hpp"

namespace verify::dto {



struct ToolsListResult {
    [[nodiscard]] static json::Object to_json();
};

}
