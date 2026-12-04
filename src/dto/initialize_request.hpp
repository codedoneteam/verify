#pragma once

#include <string>

#include "json/access.hpp"

namespace verify::dto {

/// The parameters of the `initialize` method.
struct InitializeRequest {
    std::string protocol_version;  ///< Empty when the client named none.

    /// Reads the parameters leniently: whatever is missing or of another kind stays empty.
    [[nodiscard]] static InitializeRequest from_json(const json::Value& params);
};

}  // namespace verify::dto
