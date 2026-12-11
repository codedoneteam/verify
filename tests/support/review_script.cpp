#include "support/review_script.hpp"

#include "support/provider_replies.hpp"

namespace verify::test_support {

void script_successful_review(FakePost& post, std::string_view answer) {
    post.reply(models::Stage::DeepSeek, responses_reply("DeepSeek critique"))
        .reply(models::Stage::Gemini, gemini_reply("facts"))
        .reply(models::Stage::Gemini, external_search_reply())
        .reply(models::Stage::Gemini, gemini_reply("Gemini critique"))
        .reply(models::Stage::Critique, fable_reply("Claude critique"))
        .reply(models::Stage::Luna, responses_reply(answer));
}

}  // namespace verify::test_support
