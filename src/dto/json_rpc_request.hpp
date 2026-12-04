#pragma once

#include <string>

#include "json/access.hpp"

namespace verify::dto {

/// A JSON-RPC 2.0 message from the client: a request, or a notification when it has no `id`.
struct JsonRpcRequest {
    bool is_object{false};  ///< The message was a JSON object at all.
    std::string jsonrpc;
    bool has_id{false};
    json::Value id;  ///< Null when the message had none.
    std::string method;
    json::Value params;            ///< Null when the message had none.
    std::string protocol_version;  ///< From `params._meta`; empty when the client named none.

    /// Reads the envelope leniently: nothing is rejected here, see is_well_formed().
    [[nodiscard]] static JsonRpcRequest from_json(const json::Value& message);

    /// True for an object that says "2.0", names a method and has no or object parameters.
    [[nodiscard]] bool is_well_formed() const;

    /// True when the id is a string or an integer, the only kinds JSON-RPC accepts here.
    [[nodiscard]] bool has_valid_id() const;
};

}  // namespace verify::dto
