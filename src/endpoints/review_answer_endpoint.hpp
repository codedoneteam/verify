#pragma once

#include "json/access.hpp"
#include "services/job_store.hpp"

namespace verify::endpoints {

/// The `review_answer` tool: starts the paid review of an answer, or rejoins the one that already
/// serves the request.
class ReviewAnswerEndpoint {
public:
    /// Keeps a reference to `jobs`, which must outlive the endpoint.
    explicit ReviewAnswerEndpoint(services::JobStore& jobs);

    /// Returns the tool result: the job status, or an error that tells the client what to fix.
    /// Whatever is wrong with the arguments becomes a tool error; nothing is thrown for it.
    [[nodiscard]] json::Object handle(const json::Value& arguments) const;

private:
    services::JobStore& jobs_;
};

}  // namespace verify::endpoints
