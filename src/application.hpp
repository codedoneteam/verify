#pragma once

#include <iosfwd>

#include "endpoints/get_review_endpoint.hpp"
#include "endpoints/json_rpc_endpoint.hpp"
#include "endpoints/review_answer_endpoint.hpp"
#include "models/config.hpp"
#include "services/curl_global.hpp"
#include "services/job_store.hpp"
#include "services/post_request.hpp"
#include "services/review_pipeline.hpp"

namespace verify {

/// The whole MCP server, wired together: the review pipeline, the job store, the endpoints and the
/// STDIO transport.
class Application {
public:
    /// `post` is the transport to the providers; tests replace it so that nothing is paid for. By
    /// default it is `http_post`, with every request recorded in the log file of `config`.
    /// @throws std::runtime_error when libcurl cannot be initialized.
    explicit Application(const models::Config& config, services::PostFunction post = {});

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    Application(Application&&) = delete;
    Application& operator=(Application&&) = delete;
    ~Application() = default;

    /// Serves MCP on the given streams until the input ends.
    void run(std::istream& in, std::ostream& out);

private:
    // The order matters: each member uses the ones above it, and they are destroyed in reverse.
    services::CurlGlobal curl_;
    services::ReviewPipeline pipeline_;
    services::JobStore jobs_;
    endpoints::ReviewAnswerEndpoint review_answer_;
    endpoints::GetReviewEndpoint get_review_;
    endpoints::JsonRpcEndpoint rpc_;
};

}  // namespace verify
