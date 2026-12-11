#pragma once

#include <optional>
#include <string>

#include "json/access.hpp"

namespace verify::dto {


struct ToolResult {
    std::string text;
    bool is_error{false};
    std::optional<json::Object> structured;


    [[nodiscard]] static ToolResult error(std::string text);

    [[nodiscard]] json::Object to_json() const;
};

}
