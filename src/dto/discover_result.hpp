#pragma once

#include "json/access.hpp"

namespace verify::dto {

/// The answer to `server/discover`, the stateless counterpart of `initialize`.
struct DiscoverResult {
    [[nodiscard]] static json::Object to_json();
};

}  // namespace verify::dto
