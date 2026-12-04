#pragma once

#include <chrono>
#include <string>

#include "models/provider.hpp"
#include "models/stage.hpp"
#include "models/usage.hpp"

namespace verify::services {

/// What the log file keeps of one request to a provider: the answer, or what went wrong.
struct ProviderRecord {
    models::Provider provider{models::Provider::Claude};
    models::Stage stage{models::Stage::Critique};
    /// The HTTP status of the answer; 0 when none arrived, as in a transport failure.
    int status = 0;
    std::chrono::milliseconds elapsed{0};
    /// The code of the failure, as `UpstreamError` has it; empty for a success.
    std::string code;
    /// A success: why the provider stopped (`end_turn`, `completed`). A failure: what it said, or
    /// else what Verify made of it.
    std::string reason;
    /// A failure the provider named: its error type or code.
    std::string error_type;
    /// The id the provider gave the request in its headers.
    std::string request_id;
    /// What the request used. For a failure this is what the stream had counted when it broke off,
    /// and the real use may be higher.
    models::Usage usage;
    /// True when `usage` is only a lower bound: a Claude stream that broke off has told its input
    /// tokens and the searches it asked for, but not its output tokens, which come at its end.
    bool usage_is_partial = false;
};

}  // namespace verify::services
