#pragma once

#include <cstdint>

namespace verify::models {


enum class JobRejection : std::uint8_t {
    AnotherReviewRunning,
    RequestIdReused,
};

}
