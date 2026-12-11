#include "services/final_url_check.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>

#include "models/failure.hpp"

namespace verify::services {
namespace {

constexpr std::string_view kTrailingPunctuation = ".,;:!?*'";

using Registries = std::initializer_list<std::reference_wrapper<const EvidenceRegistry>>;
enum class UrlStyle { Prose, MarkdownDestination, AngleDelimited };

bool contains_url(Registries registries, std::string_view url) {
    return std::ranges::any_of(registries, [url](const EvidenceRegistry& evidence) {
        return evidence.contains(url);
    });
}

std::string lowercase(std::string_view text) {
    std::string lower(text);
    for (char& character : lower) {
        character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    }
    return lower;
}

bool ends_url(char character) {
    return std::isspace(static_cast<unsigned char>(character)) != 0 || character == '<' ||
           character == '>' || character == '"' || character == '`';
}



std::size_t url_end(std::string_view text, std::size_t start, UrlStyle style) {
    int open_parentheses = 0;
    int open_brackets = 0;
    std::size_t end = start;
    for (; end < text.size(); ++end) {
        const char character = text[end];


        if (ends_url(character) || (character == '\\' && style == UrlStyle::Prose)) {
            break;
        }
        if (character == '(' && style != UrlStyle::AngleDelimited) {
            ++open_parentheses;
        }
        if (character == ')' && style != UrlStyle::AngleDelimited) {
            if (open_parentheses == 0) {
                break;
            }
            --open_parentheses;
        }
        if (character == '[') {
            ++open_brackets;
        }
        if (character == ']' && style == UrlStyle::Prose) {
            if (open_brackets == 0) {
                break;
            }
            --open_brackets;
        }
    }
    return end;
}

UrlStyle url_style(std::string_view text, std::size_t start) {
    const std::string_view before_url = text.substr(0, start);
    if (before_url.ends_with('<')) {
        return UrlStyle::AngleDelimited;
    }
    const std::size_t end = before_url.find_last_not_of(" \t\r\n");
    if (end == std::string_view::npos) {
        return UrlStyle::Prose;
    }
    const std::string_view prefix = before_url.substr(0, end + 1);
    if (prefix.ends_with("](")) {
        return UrlStyle::MarkdownDestination;
    }
    if (prefix.ends_with("]:")) {
        const std::size_t line_break = prefix.find_last_of("\r\n");
        const std::string_view line =
            line_break == std::string_view::npos ? prefix : prefix.substr(line_break + 1);
        const std::size_t first = line.find_first_not_of(" \t>");
        if (first != std::string_view::npos && line[first] == '[') {
            return UrlStyle::MarkdownDestination;
        }
    }
    return UrlStyle::Prose;
}


std::string_view without_trailing_punctuation(std::string_view url, Registries registries) {
    while (!contains_url(registries, url) && !url.empty() &&
           kTrailingPunctuation.find(url.back()) != std::string_view::npos) {
        url.remove_suffix(1);
    }
    return url;
}

bool starts_url(const std::string& lower, std::size_t position) {
    return lower.compare(position, 7, "http://") == 0 ||
           lower.compare(position, 8, "https://") == 0;
}

}

void require_known_urls(std::string_view text, Registries registries) {
    const std::string lower = lowercase(text);
    std::size_t position = 0;
    while ((position = lower.find("http", position)) != std::string::npos) {
        if (!starts_url(lower, position)) {
            position += 4;
            continue;
        }
        const UrlStyle style = url_style(text, position);
        const std::size_t end = url_end(text, position, style);
        const std::string_view raw_url = text.substr(position, end - position);
        const std::string_view url =
            style == UrlStyle::Prose ? without_trailing_punctuation(raw_url, registries) : raw_url;
        if (!contains_url(registries, url)) {
            throw models::Failure(
                models::Stage::Validation,
                "UNVERIFIED_URL",
                "Final answer contains a URL absent from native evidence");
        }
        position = end;
    }
}

}
