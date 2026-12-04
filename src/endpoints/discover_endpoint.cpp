#include "endpoints/discover_endpoint.hpp"

#include "dto/discover_result.hpp"

namespace verify::endpoints {

json::Object DiscoverEndpoint::handle() {
    return dto::DiscoverResult::to_json();
}

}  // namespace verify::endpoints
