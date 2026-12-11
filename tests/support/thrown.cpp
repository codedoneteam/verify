#include "support/thrown.hpp"

#include <stdexcept>

namespace verify::test_support {

models::Failure failure_of(const std::function<void()>& action) {
    try {
        action();
    } catch (const models::Failure& failure) {
        return failure;
    }
    throw std::logic_error("a Failure was expected, but nothing was thrown");
}

services::UpstreamError upstream_error_of(const std::function<void()>& action) {
    try {
        action();
    } catch (const services::UpstreamError& error) {
        return error;
    }
    throw std::logic_error("an UpstreamError was expected, but nothing was thrown");
}

}  // namespace verify::test_support
