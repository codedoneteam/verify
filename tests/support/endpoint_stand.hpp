#pragma once

#include <chrono>

#include "endpoints/get_review_endpoint.hpp"
#include "endpoints/json_rpc_endpoint.hpp"
#include "endpoints/review_answer_endpoint.hpp"
#include "services/job_store.hpp"
#include "services/review_pipeline.hpp"
#include "support/cerr_capture.hpp"
#include "support/fake_post.hpp"

namespace verify::test_support {

/// The MCP server without its transport: a review pipeline fed by a scripted FakePost, the job
/// store, the tool endpoints and the JSON-RPC router, wired the way Application wires them. The
/// diagnostics of the reviews are collected instead of printed.
class EndpointStand {
public:
    /// `wait` is how long the job store waits for a running review before it reports it pending.
    explicit EndpointStand(std::chrono::milliseconds wait = std::chrono::seconds(5));

    EndpointStand(const EndpointStand&) = delete;
    EndpointStand& operator=(const EndpointStand&) = delete;
    EndpointStand(EndpointStand&&) = delete;
    EndpointStand& operator=(EndpointStand&&) = delete;
    ~EndpointStand() = default;

    [[nodiscard]] FakePost& post() { return post_; }
    [[nodiscard]] const FakePost& post() const { return post_; }
    [[nodiscard]] services::JobStore& jobs() { return jobs_; }
    [[nodiscard]] const CerrCapture& log() const { return log_; }
    [[nodiscard]] const endpoints::ReviewAnswerEndpoint& review_answer() const {
        return review_answer_;
    }
    [[nodiscard]] const endpoints::GetReviewEndpoint& get_review() const { return get_review_; }
    [[nodiscard]] const endpoints::JsonRpcEndpoint& rpc() const { return rpc_; }

private:
    // The order matters: each member uses the ones above it. The log is first, so that it
    // outlives the worker thread of a review, which is joined when the job store is destroyed.
    CerrCapture log_;
    FakePost post_;
    services::ReviewPipeline pipeline_;
    services::JobStore jobs_;
    endpoints::ReviewAnswerEndpoint review_answer_;
    endpoints::GetReviewEndpoint get_review_;
    endpoints::JsonRpcEndpoint rpc_;
};

}  // namespace verify::test_support
