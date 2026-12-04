#pragma once

#include <string>

#include "json/access.hpp"

namespace verify::dto {

/// The answer to `initialize`: the negotiated version, the capabilities and who is answering.
struct InitializeResult {
    std::string protocol_version;

    [[nodiscard]] json::Object to_json() const;
};

}  // namespace verify::dto
