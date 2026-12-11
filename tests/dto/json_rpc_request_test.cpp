#include "dto/json_rpc_request.hpp"

#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using verify::dto::JsonRpcRequest;
using verify::test_support::parse;

TEST_CASE("JsonRpcRequest: from_json reads the members of a request") {
    const JsonRpcRequest request = JsonRpcRequest::from_json(
        parse(R"({"jsonrpc":"2.0","id":7,"method":"tools/list","params":{"cursor":"c"}})"));

    expect(request.is_object, "is an object");
    expect_eq(request.jsonrpc, "2.0", "jsonrpc");
    expect(request.has_id, "has an id");
    expect_eq(request.id, parse("7"), "id");
    expect_eq(request.method, "tools/list", "method");
    expect_eq(request.params, parse(R"({"cursor":"c"})"), "params");
}

TEST_CASE("JsonRpcRequest: from_json tells a missing id from a null one") {
    const JsonRpcRequest without_id = JsonRpcRequest::from_json(parse(R"({"method":"ping"})"));
    const JsonRpcRequest null_id =
        JsonRpcRequest::from_json(parse(R"({"id":null,"method":"ping"})"));

    expect(!without_id.has_id, "no id");
    expect(null_id.has_id, "null id is an id");
}

TEST_CASE("JsonRpcRequest: from_json reads the protocol version from params._meta") {
    const JsonRpcRequest request = JsonRpcRequest::from_json(parse(
        R"({"method":"ping","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28"}}})"));

    expect_eq(request.protocol_version, "2026-07-28", "protocol version");
}

TEST_CASE(
    "JsonRpcRequest: from_json leaves the protocol version empty unless it is text in _meta") {
    struct Case {
        const char* label;
        const char* message;
    };
    const Case cases[] = {
        {"no params", R"({"method":"ping"})"},
        {"no _meta", R"({"method":"ping","params":{}})"},
        {"_meta not an object", R"({"method":"ping","params":{"_meta":"x"}})"},
        {"version not text",
         R"({"method":"ping","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":5}}})"},
        {"other key", R"({"method":"ping","params":{"_meta":{"protocolVersion":"2026-07-28"}}})"},
        {"params not an object", R"({"method":"ping","params":[]})"},
    };

    for (const Case& test : cases) {
        expect_eq(JsonRpcRequest::from_json(parse(test.message)).protocol_version, "", test.label);
    }
}

TEST_CASE("JsonRpcRequest: is_well_formed accepts an object of version 2.0 with a method") {
    const char* const messages[] = {
        R"({"jsonrpc":"2.0","method":"ping"})",
        R"({"jsonrpc":"2.0","id":1,"method":"ping","params":null})",
        R"({"jsonrpc":"2.0","id":1,"method":"ping","params":{}})",
        R"({"jsonrpc":"2.0","id":"x","method":"notifications/initialized","extra":true})",
    };

    for (const char* message : messages) {
        expect(JsonRpcRequest::from_json(parse(message)).is_well_formed(), message);
    }
}

TEST_CASE("JsonRpcRequest: is_well_formed rejects what is not a JSON-RPC 2.0 request") {
    const char* const messages[] = {
        "[]",
        R"("text")",
        "42",
        "null",
        R"({"id":1,"method":"ping"})",
        R"({"jsonrpc":"1.0","id":1,"method":"ping"})",
        R"({"jsonrpc":2.0,"id":1,"method":"ping"})",
        R"({"jsonrpc":"2.0","id":1})",
        R"({"jsonrpc":"2.0","id":1,"method":""})",
        R"({"jsonrpc":"2.0","id":1,"method":5})",
        R"({"jsonrpc":"2.0","id":1,"method":"ping","params":5})",
        R"({"jsonrpc":"2.0","id":1,"method":"ping","params":[]})",
        R"({"jsonrpc":"2.0","id":1,"method":"ping","params":"x"})",
    };

    for (const char* message : messages) {
        expect(!JsonRpcRequest::from_json(parse(message)).is_well_formed(), message);
    }
}

TEST_CASE("JsonRpcRequest: has_valid_id accepts text and whole numbers") {
    const char* const ids[] = {
        R"("abc")", R"("")", "0", "-7", "18446744073709551615", "-9223372036854775808"};

    for (const char* id : ids) {
        const JsonRpcRequest request = JsonRpcRequest::from_json(
            parse(std::string(R"({"jsonrpc":"2.0","method":"ping","id":)") + id + "}"));

        expect(request.has_valid_id(), id);
    }
}

TEST_CASE("JsonRpcRequest: has_valid_id rejects fractions, booleans, null, objects and arrays") {
    const char* const ids[] = {"1.5", "1e2", "true", "null", R"({"a":1})", "[1]"};

    for (const char* id : ids) {
        const JsonRpcRequest request = JsonRpcRequest::from_json(
            parse(std::string(R"({"jsonrpc":"2.0","method":"ping","id":)") + id + "}"));

        expect(!request.has_valid_id(), id);
    }
}

}  // namespace
