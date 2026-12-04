#pragma once

#include <string_view>

#include "services/evidence_registry.hpp"

namespace verify::services {

/// Checks that every explicit http(s) link in the final answer is a source the review has seen.
/// Links are read from Markdown and plain text and are never rewritten; a URL that is unknown is
/// refused even when it looks harmless.
///
/// @throws models::Failure (stage Validation, code UNVERIFIED_URL) for the first unknown link.
void require_known_urls(std::string_view text, const EvidenceRegistry& evidence);

}  // namespace verify::services
