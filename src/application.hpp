#pragma once

#include <iosfwd>

#include "endpoints/get_review_endpoint.hpp"
#include "endpoints/json_rpc_endpoint.hpp"
#include "endpoints/review_answer_endpoint.hpp"
#include "models/config.hpp"
#include "services/curl_global.hpp"
#include "services/job_store.hpp"
#include "services/post_request.hpp"
#include "services/review_pipeline.hpp"

namespace verify {



class Application {
public:



    explicit Application(const models::Config& config, services::PostFunction post = {});

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    Application(Application&&) = delete;
    Application& operator=(Application&&) = delete;
    ~Application() = default;


    void run(std::istream& in, std::ostream& out);

private:

    services::CurlGlobal curl_;
    services::ReviewPipeline pipeline_;
    services::JobStore jobs_;
    endpoints::ReviewAnswerEndpoint review_answer_;
    endpoints::GetReviewEndpoint get_review_;
    endpoints::JsonRpcEndpoint rpc_;
};

}
