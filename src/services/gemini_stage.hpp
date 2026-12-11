#pragma once

#include <string>

#include "json/access.hpp"
#include "models/config.hpp"
#include "services/evidence_registry.hpp"
#include "services/post_request.hpp"

namespace verify::services {


class GeminiStage {
public:

    struct Result {
        std::string critique;
        EvidenceRegistry sources;
    };


    GeminiStage(const models::Config& config, PostFunction post);

    [[nodiscard]] Result run(const json::Object& input) const;

private:
    const models::Config& config_;
    PostFunction post_;
};

}
