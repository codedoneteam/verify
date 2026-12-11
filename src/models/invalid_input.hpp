#pragma once

#include <stdexcept>

namespace verify::models {



struct InvalidInput : std::runtime_error {
    using std::runtime_error::runtime_error;
};

}
