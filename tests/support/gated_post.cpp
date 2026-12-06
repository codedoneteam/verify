#include "support/gated_post.hpp"

#include <memory>
#include <stdexcept>

#include "support/provider_replies.hpp"

namespace verify::test_support {

void hold_next_call(FakePost& post, Gate& arrived, Gate& release) {
    const auto astra_arrived = std::make_shared<Gate>();
    post.respond_with(models::Stage::Astra, [astra_arrived](const services::PostRequest&) {
        astra_arrived->open();
        return astra_reply("Astra critique");
    });
    post.respond_with(
        models::Stage::Critique,
        [astra_arrived, &arrived, &release](const services::PostRequest&) -> json::Value {
            astra_arrived->wait();
            arrived.open();
            release.wait();
            throw std::runtime_error("released by the test");
        });
}

}  // namespace verify::test_support
