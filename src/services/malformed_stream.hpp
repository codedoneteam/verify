#pragma once

#include <stdexcept>

namespace verify::services {

/// A provider's event stream is malformed, truncated or out of order.
struct MalformedStream : std::runtime_error {
    MalformedStream() : std::runtime_error("Invalid or incomplete upstream SSE stream") {}
};

}  // namespace verify::services
