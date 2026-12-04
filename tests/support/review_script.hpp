#pragma once

#include <string_view>

#include "support/fake_post.hpp"

namespace verify::test_support {

/// Scripts the two upstream answers of a successful review: the critique and OpenAI's `answer`. The
/// critique finds the one source kFactsUrl, so an answer may link it and no other.
void script_successful_review(FakePost& post, std::string_view answer = "Eight planets.");

}  // namespace verify::test_support
