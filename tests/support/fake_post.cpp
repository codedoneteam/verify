#include "support/fake_post.hpp"

#include <stdexcept>
#include <utility>

#include "services/upstream_error.hpp"

namespace verify::test_support {

FakePost& FakePost::reply(json::Value response) {
    return respond_with(
        [response = std::move(response)](const services::PostRequest&) { return response; });
}

FakePost& FakePost::fail(std::string code) {
    return respond_with([code = std::move(code)](const services::PostRequest&) -> json::Value {
        throw services::UpstreamError(code, "fake upstream failure " + code);
    });
}

FakePost& FakePost::respond_with(Responder responder) {
    const std::scoped_lock lock(mutex_);
    script_.push_back(std::move(responder));
    return *this;
}

services::PostFunction FakePost::function() {
    return [this](const services::PostRequest& request) { return answer(request); };
}

std::vector<services::PostRequest> FakePost::requests() const {
    const std::scoped_lock lock(mutex_);
    return requests_;
}

std::size_t FakePost::call_count() const {
    const std::scoped_lock lock(mutex_);
    return requests_.size();
}

json::Value FakePost::answer(const services::PostRequest& request) {
    Responder responder;
    {
        const std::scoped_lock lock(mutex_);
        requests_.push_back(request);
        if (script_.empty()) {
            throw std::logic_error(
                "FakePost: unexpected upstream call number " + std::to_string(requests_.size()));
        }
        responder = std::move(script_.front());
        script_.pop_front();
    }
    return responder(request);
}

}  // namespace verify::test_support
