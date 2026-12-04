#pragma once

#include <string>

#include "json/access.hpp"

namespace verify::dto {

/// The parameters of `tools/call`: which tool, with which arguments.
struct ToolCallRequest {
    std::string name;       ///< Empty when the request named no tool.
    json::Value arguments;  ///< Null when the request had none.

    /// Reads the parameters leniently; the tool's own request type checks the arguments.
    [[nodiscard]] static ToolCallRequest from_json(const json::Value& params);
};

}  // namespace verify::dto
