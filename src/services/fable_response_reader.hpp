#pragma once

#include <cstddef>
#include <set>
#include <string>
#include <vector>

#include "json/access.hpp"
#include "models/stage.hpp"
#include "models/usage.hpp"
#include "services/evidence_registry.hpp"

namespace verify::services {





class FableResponseReader {
public:
    FableResponseReader(models::Stage stage, EvidenceRegistry& evidence);



    void read(const json::Value& response);


    [[nodiscard]] const models::Usage& usage() const noexcept { return usage_; }


    [[nodiscard]] std::size_t successful_searches() const noexcept { return search_ids_.size(); }

    [[nodiscard]] const std::string& report() const noexcept { return report_; }



    [[nodiscard]] const json::Array& unavailable_documents() const noexcept { return unavailable_; }



    [[nodiscard]] std::size_t refused_searches() const noexcept { return refused_searches_; }

private:
    struct FetchedDocument {
        std::string url;
        std::string title;
    };

    void read_block(const json::Value& block);
    void read_text_block(const json::Value& block);
    [[nodiscard]] std::string read_citation(const json::Value& citation);
    [[nodiscard]] std::string read_document_citation(const json::Value& citation);
    void read_search_result(const json::Value& block);
    void read_search_error(const json::Value& error);
    void read_fetch_result(const json::Value& result);
    void read_fetched_document(const json::Value& result);
    void read_fetch_error(const json::Value& result);

    models::Stage stage_;
    EvidenceRegistry& evidence_;
    models::Usage usage_;
    std::set<std::string> search_ids_;
    std::string report_;
    json::Array unavailable_;
    std::size_t refused_searches_{0};
    std::vector<FetchedDocument> fetched_documents_;
};

}
