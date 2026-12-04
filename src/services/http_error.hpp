#pragma once

#include <string_view>

#include "models/provider.hpp"
#include "services/upstream_error.hpp"

namespace verify::services {

/// The failure of a request that `provider` answered with the HTTP `status` and `body`, where the
/// status is not a success.
///
/// A refusal that only the owner of the account can lift gets a code of its own and a message that
/// says what to do: CREDIT_EXHAUSTED (no credit or quota left) and USAGE_LIMIT_REACHED (a spending
/// limit is reached). Any other answer is HTTP_<status>; when the provider names the kind of error
/// with an identifier such as `overloaded_error`, the message names it too.
///
/// The text of a message of the provider is only matched, never repeated: it may quote the request.
[[nodiscard]] UpstreamError http_error(
    models::Provider provider, long status, std::string_view body);

}  // namespace verify::services
