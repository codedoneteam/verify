#pragma once

#include <chrono>
#include <string>

#include "json/access.hpp"
#include "models/config.hpp"
#include "models/stage.hpp"
#include "services/evidence_registry.hpp"
#include "services/post_request.hpp"

namespace verify::services {

/// One pass of Claude Fable over a question: a streamed request with the native Web Search and Web
/// Fetch tools, continued after every `pause_turn` until the turn is complete.
///
/// Keeps a reference to the configuration, which must outlive the stage.
class FableStage {
public:
    FableStage(const models::Config& config, PostFunction post);

    /// Runs the pass and returns its report. Every source that was seen is added to `evidence`.
    ///
    /// The stage fails when the time limit passes, the provider stops early or refuses, a tool
    /// reports an error, or no web search succeeded: a model's claim to have searched is not
    /// enough.
    ///
    /// @throws models::Failure with the code of the failed check.
    /// @throws UpstreamError when the request itself fails.
    [[nodiscard]] std::string run(
        models::Stage stage,
        const std::string& system_prompt,
        const json::Object& input,
        EvidenceRegistry& evidence) const;

private:
    using TimePoint = std::chrono::steady_clock::time_point;

    [[nodiscard]] json::Object build_request(
        const std::string& system_prompt, const json::Object& input) const;
    [[nodiscard]] json::Value send(
        models::Stage stage, const json::Object& request, TimePoint deadline) const;

    const models::Config& config_;
    PostFunction post_;
};

}  // namespace verify::services
