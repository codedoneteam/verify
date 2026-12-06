#include "support/review_script.hpp"

#include "support/json_builders.hpp"
#include "support/provider_replies.hpp"

namespace verify::test_support {

void script_successful_review(FakePost& post, std::string_view answer) {
    post.reply(
            models::Stage::Critique,
            parse(
                R"({"stop_reason":"end_turn","content":[{"type":"text","text":"Fable critique"}]})"))
        .reply(models::Stage::Astra, astra_reply("Astra critique"))
        .reply(models::Stage::Luna, astra_reply(answer));
}

}  // namespace verify::test_support
