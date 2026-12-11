#pragma once

#include <optional>

#include "models/provider.hpp"
#include "models/rates.hpp"

namespace verify::models {


struct RateCard {
    std::optional<Rates> claude{};
    std::optional<Rates> luna{};


    [[nodiscard]] std::optional<Rates> of(Provider provider) const noexcept {
        switch (provider) {
            case Provider::Claude:
                return claude;
            case Provider::OpenAI:
                return luna;
            case Provider::Gemini:
            case Provider::DeepSeek:
                return std::nullopt;
        }
        return std::nullopt;
    }
};

}
