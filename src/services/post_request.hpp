#pragma once

#include <chrono>
#include <functional>
#include <string>
#include <vector>

#include "json/access.hpp"
#include "models/provider.hpp"
#include "models/stage.hpp"

namespace verify::services {

using Headers = std::vector<std::string>;

/// One POST request to a provider.
struct PostRequest {
    models::Provider provider{models::Provider::Claude};
    /// The review stage the request is made for; it only labels the log.
    models::Stage stage{models::Stage::Critique};
    std::string url;
    std::string body;
    Headers headers;
    std::chrono::seconds timeout{0};
};

/// Sends a request and returns the parsed JSON response. This is the seam between the pipeline and
/// the network; tests replace it.
using PostFunction = std::function<json::Value(const PostRequest&)>;

}  // namespace verify::services
