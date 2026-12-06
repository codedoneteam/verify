#pragma once

#include <string>

#include "json/access.hpp"
#include "models/config.hpp"
#include "services/post_request.hpp"

namespace verify::services {

/// Sends text-only requests to the OpenAI Responses API for either critique or synthesis.
class OpenAiStage {
public:
    OpenAiStage(const models::Config& config, PostFunction post);

    /// Sends `input` to Astra or Luna and returns the response text.
    ///
    /// @throws models::Failure when the response is incomplete, refused or empty.
    /// @throws UpstreamError when the request itself fails.
    [[nodiscard]] std::string run(
        const json::Object& input, models::Stage stage = models::Stage::Astra) const;

private:
    [[nodiscard]] json::Object build_request(const json::Object& input, models::Stage stage) const;

    const models::Config& config_;
    PostFunction post_;
};

}  // namespace verify::services
