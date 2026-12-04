#pragma once

#include "json/access.hpp"

namespace verify::services {

/// Takes the final response out of the events of an OpenAI Responses stream.
class OpenAiStreamAssembler {
public:
    /// Feeds the next event. Only `response.completed` carries data.
    /// @throws MalformedStream when the response completes twice or has no response object.
    void consume(const json::Value& event);

    /// Returns the completed response.
    /// @throws MalformedStream when the stream ended without `response.completed`.
    [[nodiscard]] json::Value finish();

private:
    json::Value completed_;
    bool finished_{false};
};

}  // namespace verify::services
