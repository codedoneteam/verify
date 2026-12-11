#pragma once

#include "json/access.hpp"

namespace verify::dto {


struct DiscoverResult {
    [[nodiscard]] static json::Object to_json();
};

}
