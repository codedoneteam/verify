#pragma once

#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "json/access.hpp"
#include "services/post_request.hpp"

namespace verify::test_support {

/// A scripted stand-in for the network. Each expected call gets the next answer of the script; a
/// call beyond the script throws, so an unexpected paid request cannot go unnoticed. Every request
/// is logged for the test to inspect afterwards.
///
/// Safe to call from the worker thread of a review while the test thread reads the log.
class FakePost {
public:
    using Responder = std::function<json::Value(const services::PostRequest&)>;

    /// Answers the next call with `response`.
    FakePost& reply(json::Value response);

    /// Fails the next call the way a provider failure does, with the given code.
    FakePost& fail(std::string code);

    /// Answers the next call with whatever `responder` returns or throws.
    FakePost& respond_with(Responder responder);

    /// Scripts the next request for a particular stage regardless of the order of other stages.
    FakePost& respond_with(models::Stage stage, Responder responder);
    FakePost& reply(models::Stage stage, json::Value response);
    FakePost& fail(models::Stage stage, std::string code);

    /// The function to hand to the code under test. The FakePost must outlive it.
    [[nodiscard]] services::PostFunction function();

    /// The requests received so far, oldest first.
    [[nodiscard]] std::vector<services::PostRequest> requests() const;

    [[nodiscard]] std::size_t call_count() const;

private:
    json::Value answer(const services::PostRequest& request);

    mutable std::mutex mutex_;
    std::deque<Responder> script_;
    std::map<models::Stage, std::deque<Responder>> stage_scripts_;
    std::vector<services::PostRequest> requests_;
};

}  // namespace verify::test_support
