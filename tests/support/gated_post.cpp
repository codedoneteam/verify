#include "support/gated_post.hpp"

#include <memory>
#include <stdexcept>

#include "support/provider_replies.hpp"

namespace verify::test_support {

void hold_next_call(FakePost& post, Gate& arrived, Gate& release) {
    const auto deepseek_arrived = std::make_shared<Gate>();
    post.respond_with(models::Stage::DeepSeek, [deepseek_arrived](const services::PostRequest&) {
        deepseek_arrived->open();
        return responses_reply("DeepSeek critique");
    });
    const auto claude_arrived = std::make_shared<Gate>();
    post.respond_with(models::Stage::Critique, [claude_arrived](const services::PostRequest&) {
        claude_arrived->open();
        return fable_reply("Claude critique");
    });
    post.respond_with(
        models::Stage::Gemini,
        [deepseek_arrived, claude_arrived, &arrived, &release](const services::PostRequest&) -> json::Value {
            deepseek_arrived->wait();
            claude_arrived->wait();
            arrived.open();
            release.wait();
            throw std::runtime_error("released by the test");
        });
    post.fail(models::Stage::Gemini, "HTTP_429");
    post.reply(models::Stage::Luna, responses_reply("Eight planets."));
}

}  // namespace verify::test_support
