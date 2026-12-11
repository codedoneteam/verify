#pragma once

#include <string_view>

#include "support/fake_post.hpp"

namespace verify::test_support {

inline constexpr std::string_view kScriptedReview =
    "## Критика DeepSeek\n\nDeepSeek critique\n\n"
    "## Критика Gemini\n\nGemini critique\n\n"
    "## Критика Claude\n\nClaude critique\nNative source: https://example.org/facts\n\n\n"
    "## Итоговый ответ Astra\n\nEight planets.";

void script_successful_review(FakePost& post, std::string_view answer = "Eight planets.");

}  // namespace verify::test_support
