#pragma once

#include <chrono>
#include <string>

#include "models/provider.hpp"
#include "models/stage.hpp"
#include "models/usage.hpp"

namespace verify::services {


struct ProviderRecord {
    models::Provider provider{models::Provider::Claude};
    models::Stage stage{models::Stage::Critique};

    int status = 0;
    std::chrono::milliseconds elapsed{0};

    std::string code;


    std::string reason;

    std::string error_type;

    std::string request_id;


    models::Usage usage;


    bool usage_is_partial = false;
};

}
