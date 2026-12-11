#pragma once

#include <chrono>
#include <string>

#include "json/access.hpp"
#include "models/config.hpp"
#include "models/stage.hpp"
#include "services/evidence_registry.hpp"
#include "services/post_request.hpp"

namespace verify::services {





class FableStage {
public:
    FableStage(const models::Config& config, PostFunction post);







    [[nodiscard]] std::string run(
        models::Stage stage,
        const std::string& system_prompt,
        const json::Object& input,
        EvidenceRegistry& evidence,
        bool use_web_tools = true) const;

private:
    using TimePoint = std::chrono::steady_clock::time_point;

    [[nodiscard]] json::Object build_request(
        const std::string& system_prompt, const json::Object& input, bool use_web_tools) const;
    [[nodiscard]] json::Value send(
        models::Stage stage, const json::Object& request, TimePoint deadline) const;

    const models::Config& config_;
    PostFunction post_;
};

}
