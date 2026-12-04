#pragma once

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "json/access.hpp"
#include "models/stage.hpp"
#include "services/evidence_registry.hpp"

namespace verify::services {

/// Reads the responses of one Fable stage: collects the report text and the usage, records every
/// source in the evidence registry and refuses a response in which a tool reports an error.
///
/// Keeps a reference to the registry, which must outlive the reader.
class FableResponseReader {
public:
    /// Counters summed over all responses of the stage.
    struct Usage {
        std::uint64_t web_searches{0};
        std::uint64_t input_tokens{0};
        std::uint64_t output_tokens{0};
    };

    FableResponseReader(models::Stage stage, EvidenceRegistry& evidence);

    /// Reads one response: its usage and every content block.
    /// @throws models::Failure when the response is malformed or a tool reports an error.
    void read(const json::Value& response);

    [[nodiscard]] const Usage& usage() const noexcept { return usage_; }

    /// Number of distinct web searches that returned a result block; a search without hits counts.
    [[nodiscard]] std::size_t successful_searches() const noexcept { return search_ids_.size(); }

    [[nodiscard]] const std::string& report() const noexcept { return report_; }

    /// Error codes of pages that could not be fetched. They limit the evidence; they do not fail
    /// the stage.
    [[nodiscard]] const json::Array& unavailable_documents() const noexcept { return unavailable_; }

private:
    struct FetchedDocument {
        std::string url;
        std::string title;
    };

    void read_block(const json::Value& block);
    void read_text_block(const json::Value& block);
    void read_citation(const json::Value& citation);
    void read_document_citation(const json::Value& citation);
    void read_search_result(const json::Value& block);
    void read_fetch_result(const json::Value& result);
    void read_fetched_document(const json::Value& result);
    void read_fetch_error(const json::Value& result);

    models::Stage stage_;
    EvidenceRegistry& evidence_;
    Usage usage_;
    std::set<std::string> search_ids_;
    std::string report_;
    json::Array unavailable_;
    std::vector<FetchedDocument> fetched_documents_;
};

}  // namespace verify::services
