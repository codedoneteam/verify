#pragma once

#include "models/usage.hpp"

namespace verify::models {

/// What a provider charges, in US dollars. The rates are flat: the surcharge that some models add
/// for a very long request is not modelled, so a cost computed from them is an estimate.
struct Rates {
    double input_per_million_tokens{0};
    double output_per_million_tokens{0};
    double per_thousand_searches{0};

    /// The price of `usage` at these rates.
    [[nodiscard]] double cost_of(const Usage& usage) const noexcept;
};

}  // namespace verify::models
