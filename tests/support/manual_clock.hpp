#pragma once

#include <functional>

namespace verify::test_support {

/// A clock that moves only when the test says so, for code that takes its time as a function.
template <typename ClockType>
class ManualClock {
public:
    using TimePoint = typename ClockType::time_point;

    explicit ManualClock(TimePoint start) : now_(start) {}

    void advance(typename ClockType::duration by) { now_ += by; }

    [[nodiscard]] TimePoint now() const { return now_; }

    /// A function that reads this clock. The clock must outlive it.
    [[nodiscard]] std::function<TimePoint()> as_function() const {
        return [this] { return now_; };
    }

private:
    TimePoint now_;
};

}  // namespace verify::test_support
