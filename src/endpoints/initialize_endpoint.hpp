#pragma once

#include "json/access.hpp"

namespace verify::endpoints {

/// The `initialize` method of legacy clients: negotiates the protocol version.
struct InitializeEndpoint {
    /// Answers with the version the client asked for when it is one of the legacy versions, and
    /// with the newest legacy version otherwise.
    [[nodiscard]] static json::Object handle(const json::Value& params);
};

}  // namespace verify::endpoints
