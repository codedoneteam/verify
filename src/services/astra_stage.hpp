#pragma once

#include <string>

#include "json/access.hpp"
#include "models/config.hpp"
#include "services/post_request.hpp"

namespace verify::services {

/// The final arbitration by OpenAI Astra. Astra gets everything the earlier stages produced and no
/// tools of its own: it weighs the evidence it is given and never claims to have opened a source.
///
/// Keeps a reference to the configuration, which must outlive the stage.
class AstraStage {
public:
    AstraStage(const models::Config& config, PostFunction post);

    /// Sends `input` to Astra and returns the text of its final answer.
    ///
    /// @throws models::Failure when the response is incomplete, refused or empty.
    /// @throws UpstreamError when the request itself fails.
    [[nodiscard]] std::string run(const json::Object& input) const;

private:
    [[nodiscard]] json::Object build_request(const json::Object& input) const;

    const models::Config& config_;
    PostFunction post_;
};

}  // namespace verify::services
