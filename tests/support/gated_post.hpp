#pragma once

#include "support/fake_post.hpp"
#include "support/gate.hpp"

namespace verify::test_support {

/// Scripts the next upstream call so that it stops the review at a known point: the call opens
/// `arrived` as soon as the request is logged, waits until the test opens `release`, and then
/// fails. A test waits for `arrived` before it looks at the log, which makes "one request was
/// made" a fact and not a race, and keeps the review running for as long as the test needs.
void hold_next_call(FakePost& post, Gate& arrived, Gate& release);

}  // namespace verify::test_support
