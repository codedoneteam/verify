#pragma once

#include "json/access.hpp"

namespace verify::endpoints {


struct InitializeEndpoint {


    [[nodiscard]] static json::Object handle(const json::Value& params);
};

}
