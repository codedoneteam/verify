#pragma once

#include "models/usage.hpp"

namespace verify::models {



struct Rates {
    double input_per_million_tokens{0};
    double output_per_million_tokens{0};
    double per_thousand_searches{0};


    [[nodiscard]] double cost_of(const Usage& usage) const noexcept;
};

}
