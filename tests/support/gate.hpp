#pragma once

#include <chrono>
#include <future>

namespace verify::test_support {

/// A one-shot barrier that lets a test hold a worker thread at a known point and release it when
/// it chooses: the state of a race is built with a gate, never with sleeps.
class Gate {
public:
    /// Releases every waiter. Call it once.
    void open();

    /// Blocks until the gate opens.
    /// @throws std::runtime_error after `timeout`, so that a test fails instead of hanging.
    void wait(std::chrono::seconds timeout = std::chrono::seconds(10)) const;

private:
    std::promise<void> opened_;
    std::shared_future<void> signal_{opened_.get_future().share()};
};

}  // namespace verify::test_support
