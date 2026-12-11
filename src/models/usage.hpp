#pragma once

#include <cstdint>

namespace verify::models {


struct Usage {
    std::uint64_t input_tokens{0};
    std::uint64_t output_tokens{0};

    std::uint64_t web_searches{0};


    [[nodiscard]] std::uint64_t tokens() const noexcept { return input_tokens + output_tokens; }


    [[nodiscard]] bool empty() const noexcept {
        return input_tokens == 0 && output_tokens == 0 && web_searches == 0;
    }

    Usage& operator+=(const Usage& other) noexcept {
        input_tokens += other.input_tokens;
        output_tokens += other.output_tokens;
        web_searches += other.web_searches;
        return *this;
    }
};

}
