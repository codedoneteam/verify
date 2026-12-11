#pragma once

#include "support/fake_post.hpp"
#include "support/gate.hpp"

namespace verify::test_support {

/// Starts all critics, signals `arrived` and holds Gemini until the test opens `release`.
/// Once released, Gemini fails and the other critics proceed to synthesis.
void hold_next_call(FakePost& post, Gate& arrived, Gate& release);

}  // namespace verify::test_support
