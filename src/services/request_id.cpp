#include "services/request_id.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

namespace verify::services {
namespace {

constexpr std::size_t kMaxRequestIdLength = 100;
constexpr std::string_view kBlanks = " \t\r\n";

constexpr bool is_request_id_character(char letter) {
    return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') ||
           (letter >= '0' && letter <= '9') || letter == '_' || letter == '-' || letter == '.';
}

std::string lower_case(std::string_view text) {
    std::string lowered(text);
    for (char& letter : lowered) {
        if (letter >= 'A' && letter <= 'Z') {
            letter = static_cast<char>(letter - 'A' + 'a');
        }
    }
    return lowered;
}

std::string_view trimmed(std::string_view text) {
    const std::size_t first = text.find_first_not_of(kBlanks);
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(kBlanks) - first + 1);
}

}  // namespace

std::string request_id_of_header(std::string_view line) {
    const std::size_t colon = line.find(':');
    if (colon == std::string_view::npos) {
        return {};
    }
    const std::string name = lower_case(line.substr(0, colon));
    if (name != "request-id" && name != "x-request-id") {
        return {};
    }
    const std::string_view value = trimmed(line.substr(colon + 1));
    if (value.size() > kMaxRequestIdLength ||
        !std::ranges::all_of(value, is_request_id_character)) {
        return {};
    }
    return std::string(value);
}

}  // namespace verify::services
