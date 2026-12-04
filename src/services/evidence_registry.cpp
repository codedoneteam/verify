#include "services/evidence_registry.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <utility>

#include "services/url_validator.hpp"

namespace verify::services {
namespace {

constexpr std::size_t kMaxEntries = 10000;
constexpr std::size_t kMaxExcerptBytes = 8192;

/// Cuts `text` to at most `limit` bytes without splitting a UTF-8 sequence.
std::string truncate_utf8(std::string_view text, std::size_t limit) {
    if (text.size() <= limit) {
        return std::string(text);
    }
    while (limit > 0 && (static_cast<unsigned char>(text[limit]) & 0xC0U) == 0x80U) {
        --limit;
    }
    return std::string(text.substr(0, limit));
}

void add_excerpt(models::EvidenceEntry& entry, const EvidenceRegistry::Observation& observation) {
    std::string bounded = truncate_utf8(observation.text, kMaxExcerptBytes);
    const bool truncated = bounded.size() != observation.text.size();
    models::EvidenceEntry::Excerpt excerpt{
        .origin = observation.origin,
        .text = std::move(bounded),
        .truncated = truncated,
    };
    if (std::ranges::find(entry.excerpts, excerpt) == entry.excerpts.end()) {
        entry.excerpts.push_back(std::move(excerpt));
    }
}

void record(models::EvidenceEntry& entry, const EvidenceRegistry::Observation& observation) {
    if (entry.title.empty() && !observation.title.empty()) {
        entry.title = observation.title;
    }
    if (!observation.retrieved_at.empty()) {
        entry.retrieved_at = observation.retrieved_at;
    }
    if (!observation.page_age.empty()) {
        entry.page_age = observation.page_age;
    }
    if (!entry.observed(observation.origin)) {
        entry.observed_via.push_back(observation.origin);
    }
    if (!observation.text.empty()) {
        add_excerpt(entry, observation);
    }
}

json::Object excerpt_to_json(const models::EvidenceEntry::Excerpt& excerpt) {
    return {
        {"kind", models::origin_name(excerpt.origin)},
        {"text", excerpt.text},
        {"truncated", excerpt.truncated},
    };
}

json::Object entry_to_json(const models::EvidenceEntry& entry) {
    json::Array observed_via;
    for (const models::EvidenceOrigin origin : entry.observed_via) {
        observed_via.emplace_back(models::origin_name(origin));
    }
    json::Array excerpts;
    for (const models::EvidenceEntry::Excerpt& excerpt : entry.excerpts) {
        excerpts.push_back(excerpt_to_json(excerpt));
    }
    json::Object object{
        {"id", entry.id},
        {"url", entry.url},
        {"title", entry.title},
        {"published_at", nullptr},
        {
            "retrieved_at",
            entry.retrieved_at.empty() ? json::Value(nullptr) : json::Value(entry.retrieved_at),
        },
        {"observed_via", std::move(observed_via)},
        {"excerpts", std::move(excerpts)},
    };
    if (!entry.page_age.empty()) {
        object["page_age_reported_by_search"] = entry.page_age;
    }
    object["access_level"] = json::Value(entry.access_level());
    return object;
}

}  // namespace

void EvidenceRegistry::add(const Observation& observation) {
    if (!is_valid_http_url(observation.url)) {
        return;
    }
    auto entry = entries_.find(observation.url);
    if (entry == entries_.end()) {
        if (entries_.size() >= kMaxEntries) {
            throw std::runtime_error("Evidence exceeds technical capacity");
        }
        models::EvidenceEntry created;
        created.id = "S" + std::to_string(entries_.size() + 1);
        created.url = observation.url;
        entry = entries_.emplace(observation.url, std::move(created)).first;
    }
    record(entry->second, observation);
}

bool EvidenceRegistry::contains(std::string_view url) const {
    return entries_.contains(url);
}

json::Array EvidenceRegistry::to_json() const {
    json::Array entries;
    for (const auto& [url, entry] : entries_) {
        entries.push_back(entry_to_json(entry));
    }
    return entries;
}

}  // namespace verify::services
