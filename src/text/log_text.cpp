#include "text/log_text.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace verify::text {
namespace {

constexpr std::size_t kMinSecretLength = 8;
constexpr std::string_view kRedacted = "[redacted]";
constexpr std::string_view kKeyPrefix = "sk-";
constexpr std::string_view kRedactedKey = "sk-[redacted]";
/// How much must follow the prefix for text to count as a key: `sk-` and a short word are not one.
constexpr std::size_t kMinKeyBodyLength = 4;
constexpr std::string_view kEllipsis = "...";

constexpr bool is_ascii_alphanumeric(char letter) {
    return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') ||
           (letter >= '0' && letter <= '9');
}

constexpr bool is_word_character(char letter) {
    return is_ascii_alphanumeric(letter) || letter == '_';
}

constexpr bool is_key_character(char letter) {
    return is_ascii_alphanumeric(letter) || letter == '_' || letter == '-' || letter == '*';
}

std::string on_one_line(std::string_view message) {
    std::string text(message);
    for (char& letter : text) {
        const auto code = static_cast<unsigned char>(letter);
        if (code < 0x20 || code == 0x7F) {
            letter = ' ';
        }
    }
    return text;
}

std::string without_secrets(std::string text, const std::vector<std::string>& secrets) {
    for (const std::string& secret : secrets) {
        if (secret.size() < kMinSecretLength) {
            continue;
        }
        for (std::size_t at = text.find(secret); at != std::string::npos;
             at = text.find(secret, at + kRedacted.size())) {
            text.replace(at, secret.size(), kRedacted);
        }
    }
    return text;
}

std::string without_keys(const std::string& text) {
    std::string result;
    std::size_t position = 0;
    while (position < text.size()) {
        const std::size_t found = text.find(kKeyPrefix, position);
        if (found == std::string::npos) {
            result.append(text, position);
            break;
        }
        result.append(text, position, found - position);
        const std::size_t body = found + kKeyPrefix.size();
        std::size_t end = body;
        while (end < text.size() && is_key_character(text[end])) {
            ++end;
        }
        const bool starts_word = found == 0 || !is_word_character(text[found - 1]);
        if (starts_word && end - body >= kMinKeyBodyLength) {
            result += kRedactedKey;
            position = end;
        } else {
            result += kKeyPrefix;
            position = body;
        }
    }
    return result;
}

std::string cut(std::string text, std::size_t max_bytes) {
    if (text.size() <= max_bytes) {
        return text;
    }
    if (max_bytes <= kEllipsis.size()) {
        return std::string(kEllipsis.substr(0, max_bytes));
    }
    std::size_t keep = max_bytes - kEllipsis.size();
    // A UTF-8 character goes on with bytes of the form 10xxxxxx: do not cut one in two.
    while (keep > 0 && (static_cast<unsigned char>(text[keep]) & 0xC0U) == 0x80U) {
        --keep;
    }
    text.resize(keep);
    text += kEllipsis;
    return text;
}

}  // namespace

std::string log_text(
    std::string_view message, const std::vector<std::string>& secrets, std::size_t max_bytes) {
    return cut(without_keys(without_secrets(on_one_line(message), secrets)), max_bytes);
}

}  // namespace verify::text
