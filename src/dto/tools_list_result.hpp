#pragma once

#include "json/access.hpp"

namespace verify::dto {

/// The answer to `tools/list`: the two tools with their input schemas. The descriptions are read
/// by ChatGPT; they tell it to start a review only on an explicit request and never twice.
struct ToolsListResult {
    [[nodiscard]] static json::Object to_json();
};

}  // namespace verify::dto
