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


struct PostRequest {
    models::Provider provider{models::Provider::Claude};

    models::Stage stage{models::Stage::Critique};
    std::string url;
    std::string body;
    Headers headers;
    std::chrono::seconds timeout{0};

    bool suppress_provider_message{false};
};



using PostFunction = std::function<json::Value(const PostRequest&)>;

}
