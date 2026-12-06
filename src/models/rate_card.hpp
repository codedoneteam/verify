#pragma once

#include <optional>

#include "models/provider.hpp"
#include "models/rates.hpp"

namespace verify::models {

/// What each of the two providers charges. A provider whose prices are not known has none, and
/// nothing is then priced for it.
struct RateCard {
    std::optional<Rates> claude{};
    std::optional<Rates> openai{};
    std::optional<Rates> luna{};

    /// The rates of `provider`, if they are known.
    [[nodiscard]] const std::optional<Rates>& of(Provider provider) const noexcept {
        return provider == Provider::Claude ? claude : openai;
    }
};

}  // namespace verify::models
