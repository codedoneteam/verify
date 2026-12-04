#pragma once

#include <cstdint>

namespace verify::models {

/// What a provider counted for one request, or what a stage used in all of its requests.
struct Usage {
    std::uint64_t input_tokens{0};
    std::uint64_t output_tokens{0};
    /// Web searches the provider ran for the request; only Claude's native tool reports them.
    std::uint64_t web_searches{0};

    /// Input and output tokens together.
    [[nodiscard]] std::uint64_t tokens() const noexcept { return input_tokens + output_tokens; }

    /// True when nothing was counted.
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

}  // namespace verify::models
