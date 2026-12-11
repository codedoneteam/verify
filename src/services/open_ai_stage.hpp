#pragma once

#include <string>

#include "json/access.hpp"
#include "models/config.hpp"
#include "services/evidence_registry.hpp"
#include "services/post_request.hpp"

namespace verify::services {


class OpenAiStage {
public:
    OpenAiStage(const models::Config& config, PostFunction post);

    struct Result {
        std::string answer;
        EvidenceRegistry sources;
    };





    [[nodiscard]] Result run(const json::Object& input) const;

private:
    [[nodiscard]] json::Object build_request(const json::Object& input) const;

    const models::Config& config_;
    PostFunction post_;
};

}
