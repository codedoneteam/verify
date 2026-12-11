#pragma once

#include "json/access.hpp"

namespace verify::services {


class OpenAiStreamAssembler {
public:


    void consume(const json::Value& event);



    [[nodiscard]] json::Value finish();

private:
    json::Value completed_;
    bool finished_{false};
};

}
