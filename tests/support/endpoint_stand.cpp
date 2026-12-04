#include "support/endpoint_stand.hpp"

#include "support/test_config.hpp"

namespace verify::test_support {

EndpointStand::EndpointStand(std::chrono::milliseconds wait)
    : pipeline_(make_config(), post_.function()),
      jobs_(pipeline_, wait),
      review_answer_(jobs_),
      get_review_(jobs_),
      rpc_(review_answer_, get_review_) {}

}  // namespace verify::test_support
