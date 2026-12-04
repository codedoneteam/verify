#include "endpoints/tools_list_endpoint.hpp"

#include "dto/tools_list_result.hpp"

namespace verify::endpoints {

json::Object ToolsListEndpoint::handle() {
    return dto::ToolsListResult::to_json();
}

}  // namespace verify::endpoints
