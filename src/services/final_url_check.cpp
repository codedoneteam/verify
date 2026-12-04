#include "services/final_url_check.hpp"

#include <cctype>
#include <cstddef>
#include <string>

#include "models/failure.hpp"

namespace verify::services {
namespace {

constexpr std::string_view kTrailingPunctuation = ".,;:!?*'";

std::string lowercase(std::string_view text) {
    std::string lower(text);
    for (char& character : lower) {
        character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    }
    return lower;
}

bool ends_url(char character) {
    return std::isspace(static_cast<unsigned char>(character)) != 0 || character == '<' ||
           character == '>' || character == '"' || character == '`' || character == '\\' ||
           character == ']';
}

/// Index one past the last character of the URL that starts at `start`. A closing parenthesis ends
/// the URL unless the URL itself opened it, so `[text](https://example.org/a)` stops before `)`.
std::size_t url_end(std::string_view text, std::size_t start) {
    int open_parentheses = 0;
    std::size_t end = start;
    for (; end < text.size(); ++end) {
        const char character = text[end];
        if (ends_url(character)) {
            break;
        }
        if (character == '(') {
            ++open_parentheses;
        }
        if (character == ')') {
            if (open_parentheses == 0) {
                break;
            }
            --open_parentheses;
        }
    }
    return end;
}

/// The URL as the registry knows it: sentence punctuation that follows a link is not part of it.
std::string without_trailing_punctuation(std::string_view raw, const EvidenceRegistry& evidence) {
    std::string url(raw);
    while (!evidence.contains(url) && !url.empty() &&
           kTrailingPunctuation.find(url.back()) != std::string_view::npos) {
        url.pop_back();
    }
    return url;
}

bool starts_url(const std::string& lower, std::size_t position) {
    return lower.compare(position, 7, "http://") == 0 ||
           lower.compare(position, 8, "https://") == 0;
}

}  // namespace

void require_known_urls(std::string_view text, const EvidenceRegistry& evidence) {
    const std::string lower = lowercase(text);
    std::size_t position = 0;
    while ((position = lower.find("http", position)) != std::string::npos) {
        if (!starts_url(lower, position)) {
            position += 4;
            continue;
        }
        const std::size_t end = url_end(text, position);
        const std::string url =
            without_trailing_punctuation(text.substr(position, end - position), evidence);
        if (!evidence.contains(url)) {
            throw models::Failure(
                models::Stage::Validation,
                "UNVERIFIED_URL",
                "Final answer contains a URL absent from native evidence");
        }
        position = end;  // the scan always passes the scheme, so this moves on
    }
}

}  // namespace verify::services
