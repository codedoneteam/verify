#pragma once

#include "json/access.hpp"
#include "services/job_store.hpp"

namespace verify::endpoints {



class ReviewAnswerEndpoint {
public:

    explicit ReviewAnswerEndpoint(services::JobStore& jobs);



    [[nodiscard]] json::Object handle(const json::Value& arguments) const;

private:
    services::JobStore& jobs_;
};

}
