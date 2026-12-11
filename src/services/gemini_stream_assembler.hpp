#pragma once

#include <cstddef>
#include <string>

#include "json/access.hpp"

namespace verify::services {


class GeminiStreamAssembler {
public:

    void consume(const json::Value& event);

    [[nodiscard]] json::Value finish();

private:
    std::string text_;
    json::Object grounding_;
    std::size_t received_bytes_{0};
    json::Value usage_;
    bool finished_{false};
};

}
