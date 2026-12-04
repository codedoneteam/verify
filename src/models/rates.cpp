#include "models/rates.hpp"

namespace verify::models {
namespace {

constexpr double kTokensPerRate = 1e6;
constexpr double kSearchesPerRate = 1e3;

}  // namespace

double Rates::cost_of(const Usage& usage) const noexcept {
    const double input = static_cast<double>(usage.input_tokens) * input_per_million_tokens;
    const double output = static_cast<double>(usage.output_tokens) * output_per_million_tokens;
    const double searches = static_cast<double>(usage.web_searches) * per_thousand_searches;
    return ((input + output) / kTokensPerRate) + (searches / kSearchesPerRate);
}

}  // namespace verify::models
