#include "support/review_script.hpp"

#include "support/provider_replies.hpp"

namespace verify::test_support {

void script_successful_review(FakePost& post, std::string_view answer) {
    post.reply(fable_reply("research report", "search-research"))
        .reply(fable_reply("critique report", "search-critique"))
        .reply(astra_reply(answer));
}

}  // namespace verify::test_support
