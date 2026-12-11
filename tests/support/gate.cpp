#include "support/gate.hpp"

#include <stdexcept>

namespace verify::test_support {

void Gate::open() {
    opened_.set_value();
}

void Gate::wait(std::chrono::seconds timeout) const {
    if (signal_.wait_for(timeout) != std::future_status::ready) {
        throw std::runtime_error("Gate: nobody opened the gate in time");
    }
}

}  // namespace verify::test_support
