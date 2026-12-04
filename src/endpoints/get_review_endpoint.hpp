#pragma once

#include "json/access.hpp"
#include "services/job_store.hpp"

namespace verify::endpoints {

/// The `get_review` tool: reports a job again. It never starts a review, so it costs nothing.
class GetReviewEndpoint {
public:
    /// Keeps a reference to `jobs`, which must outlive the endpoint.
    explicit GetReviewEndpoint(services::JobStore& jobs);

    /// Returns the tool result: the job status, or an error for bad arguments and unknown jobs.
    [[nodiscard]] json::Object handle(const json::Value& arguments) const;

private:
    services::JobStore& jobs_;
};

}  // namespace verify::endpoints
