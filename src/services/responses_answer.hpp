#pragma once

#include <chrono>
#include <functional>
#include <string>
#include <string_view>

#include "json/access.hpp"
#include "models/provider.hpp"
#include "models/stage.hpp"

namespace verify::services {


using OutputTextSuffix = std::function<std::string(const json::Value&, std::string_view)>;



[[nodiscard]] std::string read_responses_answer(
    const json::Value& response,
    models::Provider provider,
    models::Stage stage,
    std::chrono::steady_clock::time_point started,
    const OutputTextSuffix& output_text_suffix = {});

}
