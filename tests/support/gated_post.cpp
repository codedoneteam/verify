#include "support/gated_post.hpp"

#include <stdexcept>

namespace verify::test_support {

void hold_next_call(FakePost& post, Gate& arrived, Gate& release) {
    post.respond_with([&arrived, &release](const services::PostRequest&) -> json::Value {
        arrived.open();
        release.wait();
        throw std::runtime_error("released by the test");
    });
}

}  // namespace verify::test_support
