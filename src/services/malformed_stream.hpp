#pragma once

#include <stdexcept>

namespace verify::services {


struct MalformedStream : std::runtime_error {
    MalformedStream() : std::runtime_error("Invalid or incomplete upstream SSE stream") {}
};

}
