#pragma once

#include <string>
#include <string_view>

#include "json/access.hpp"
#include "services/post_request.hpp"

namespace verify::test_support {

/// The JSON body of a request.
[[nodiscard]] json::Value body_of(const services::PostRequest& request);

/// The input document of a Fable request: the only user message carries it as JSON text.
[[nodiscard]] json::Value fable_input_of(const services::PostRequest& request);

/// The input document of a Responses API request, carried as JSON text in the `input` member.
[[nodiscard]] json::Value responses_input_of(const services::PostRequest& request);

/// The value of the header called `name`, or an empty string when the request has none.
[[nodiscard]] std::string header_value(const services::PostRequest& request, std::string_view name);

}  // namespace verify::test_support
