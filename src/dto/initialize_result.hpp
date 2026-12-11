#pragma once

#include <string>

#include "json/access.hpp"

namespace verify::dto {


struct InitializeResult {
    std::string protocol_version;

    [[nodiscard]] json::Object to_json() const;
};

}
