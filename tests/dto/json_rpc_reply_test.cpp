#include "dto/json_rpc_reply.hpp"

#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using verify::dto::JsonRpcReply;
using verify::json::Object;
using verify::json::Value;
using verify::test_support::parse;

TEST_CASE("JsonRpcReply: result wraps the payload and echoes the id") {
    const JsonRpcReply reply = JsonRpcReply::result(parse(R"("req-1")"), Object{{"answer", 42}});

    expect_eq(
        reply.body, parse(R"({"jsonrpc":"2.0","id":"req-1","result":{"answer":42}})"), "body");
    expect_eq(reply.http_status, 200, "status");
}

TEST_CASE("JsonRpcReply: error carries the code and the message") {
    const JsonRpcReply reply = JsonRpcReply::error(parse("3"), -32601, "Method not found");

    expect_eq(
        reply.body,
        parse(R"({"jsonrpc":"2.0","id":3,"error":{"code":-32601,"message":"Method not found"}})"),
        "body");
    expect_eq(reply.http_status, 200, "default status");
}

TEST_CASE("JsonRpcReply: error keeps the status it is given") {
    expect_eq(
        JsonRpcReply::error(parse("3"), -32600, "Invalid Request", 400).http_status, 400, "status");
}

TEST_CASE("JsonRpcReply: error echoes an id of any kind exactly as the client sent it") {
    const char* const ids[] = {"null", R"("x")", "1.5", R"({"a":1})", "true"};

    for (const char* id : ids) {
        const JsonRpcReply reply = JsonRpcReply::error(parse(id), -32600, "Invalid Request");

        expect_eq(reply.body.as_object().at("id"), parse(id), id);
    }
}

TEST_CASE("JsonRpcReply: unsupported_protocol_version lists what is supported and what was asked") {
    const JsonRpcReply reply = JsonRpcReply::unsupported_protocol_version(parse("1"), "1999-01-01");

    expect_eq(
        reply.body,
        parse(
            R"({"jsonrpc":"2.0","id":1,"error":{"code":-32022,"message":"Unsupported protocol version",)"
            R"("data":{"supported":["2026-07-28","2025-11-25","2025-06-18","2025-03-26"],"requested":"1999-01-01"}}})"),
        "body");
    expect_eq(reply.http_status, 400, "status");
}

TEST_CASE("JsonRpcReply: acknowledgement is the empty answer to a notification") {
    const JsonRpcReply reply = JsonRpcReply::acknowledgement();

    expect(reply.body.is_null(), "nothing is sent");
    expect_eq(reply.http_status, 202, "status");
}

}  // namespace
