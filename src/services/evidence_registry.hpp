#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>

#include "json/access.hpp"
#include "models/evidence_entry.hpp"
#include "models/evidence_origin.hpp"

namespace verify::services {



class EvidenceRegistry {
public:

    struct Observation {
        std::string url;




        std::string title{};
        models::EvidenceOrigin origin{models::EvidenceOrigin::SearchResult};
        std::string text{};
        std::string retrieved_at{};
        std::string page_age{};

    };



    void add(const Observation& observation);


    [[nodiscard]] bool contains(std::string_view url) const;


    [[nodiscard]] json::Array to_json() const;

private:
    std::map<std::string, models::EvidenceEntry, std::less<>> entries_;
};

}
