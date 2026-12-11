#include "endpoints/json_rpc_endpoint.hpp"

#include <chrono>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include "endpoints/get_review_endpoint.hpp"
#include "endpoints/review_answer_endpoint.hpp"
#include "services/job_store.hpp"
#include "services/review_pipeline.hpp"
#include "support/endpoint_stand.hpp"
#include "support/fake_post.hpp"
#include "support/json_builders.hpp"
#include "support/required.hpp"
#include "support/test.hpp"
#include "support/test_config.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using mini_test::require;
using verify::endpoints::JsonRpcEndpoint;
using verify::json::items;
using verify::json::member;
using verify::json::text_member;
using verify::json::Value;
using verify::test_support::EndpointStand;
using verify::test_support::FakePost;
using verify::test_support::make_config;
using verify::test_support::parse;
using verify::test_support::required;

constexpr const char* kParseError =
    R"({"jsonrpc":"2.0","id":null,"error":{"code":-32700,"message":"Parse error"}})";
constexpr const char* kMeta = R"("_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28"})";

/// A request of the modern protocol, which names its version in every message.
std::string modern_frame(std::string_view method, std::string_view more_params = "") {
    return R"({"jsonrpc":"2.0","id":1,"method":")" + std::string(method) + R"(","params":{)" +
           kMeta + std::string(more_params) + "}}";
}

/// The reply to `frame`; a missing reply fails the test.
Value reply_to(const EndpointStand& stand, const std::string& frame) {
    const std::optional<std::string> reply = stand.rpc().handle_frame(frame, false);
    require(reply.has_value(), "a reply was expected for " + frame);
    return parse(required(reply, "a reply"));
}

TEST_CASE("handle_frame: replies with one compact JSON line") {
    const EndpointStand stand;

    const std::optional<std::string> reply =
        stand.rpc().handle_frame(R"({"jsonrpc":"2.0","id":1,"method":"ping"})", false);

    expect_eq(
        reply, std::optional<std::string>(R"({"jsonrpc":"2.0","id":1,"result":{}})"), "reply");
}

TEST_CASE("handle_frame: answers text that is not JSON with a parse error") {
    const char* const frames[] = {
        "{invalid json", "", "   ", R"({"jsonrpc":"2.0","id":1,"method":"ping"} x)"};
    const EndpointStand stand;

    for (const char* frame : frames) {
        expect_eq(reply_to(stand, frame), parse(kParseError), frame);
    }
}

TEST_CASE("handle_frame: answers an oversized frame with an error without reading it") {
    const EndpointStand stand;

    const std::optional<std::string> reply =
        stand.rpc().handle_frame(R"({"jsonrpc":"2.0","id":1,"method":"ping"})", true);

    require(reply.has_value(), "a reply was expected");
    expect_eq(
        parse(required(reply, "a reply")),
        parse(R"({"jsonrpc":"2.0","id":null,"error":{"code":-32700,"message":"Frame too large"}})"),
        "reply");
}

TEST_CASE("handle_frame: sends nothing back for a notification") {
    const char* const frames[] = {
        R"({"jsonrpc":"2.0","method":"notifications/initialized"})",
        R"({"jsonrpc":"2.0","method":"notifications/anything","params":{"a":1}})",
        R"({"jsonrpc":"2.0","method":"notifications/initialized","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28"}}})",
    };
    const EndpointStand stand;

    for (const char* frame : frames) {
        expect_eq(stand.rpc().handle_frame(frame, false), std::nullopt, frame);
    }
}

TEST_CASE("handle_frame: serves the next frame after a rejected one") {
    const EndpointStand stand;

    expect_eq(reply_to(stand, "{oops"), parse(kParseError), "bad frame");
    expect_eq(
        reply_to(stand, R"({"jsonrpc":"2.0","id":2,"method":"ping"})"),
        parse(R"({"jsonrpc":"2.0","id":2,"result":{}})"),
        "next frame");
}

TEST_CASE("handle: rejects a message that is not a JSON-RPC 2.0 request") {
    struct Case {
        const char* label;
        const char* frame;
        const char* id;
    };
    const Case cases[] = {
        {"array", "[]", "null"},
        {"number", "42", "null"},
        {"wrong version", R"({"jsonrpc":"1.0","id":1,"method":"ping"})", "1"},
        {"no version", R"({"id":1,"method":"ping"})", "1"},
        {"no method", R"({"jsonrpc":"2.0","id":1})", "1"},
        {"empty method", R"({"jsonrpc":"2.0","id":1,"method":""})", "1"},
        {"method not text", R"({"jsonrpc":"2.0","id":1,"method":5})", "1"},
        {"params not an object", R"({"jsonrpc":"2.0","id":1,"method":"ping","params":5})", "1"},
        {"id echoed as sent",
         R"({"jsonrpc":"1.0","id":"keep-me","method":"ping"})",
         R"("keep-me")"},
    };
    const EndpointStand stand;

    for (const Case& test : cases) {
        const std::string expected = std::string(R"({"jsonrpc":"2.0","id":)") + test.id +
                                     R"(,"error":{"code":-32600,"message":"Invalid Request"}})";

        expect_eq(reply_to(stand, test.frame), parse(expected), test.label);
    }
}

TEST_CASE("handle: refuses a request without an id unless it is a notification") {
    const EndpointStand stand;

    expect_eq(
        reply_to(stand, R"({"jsonrpc":"2.0","method":"ping"})"),
        parse(
            R"({"jsonrpc":"2.0","id":null,"error":{"code":-32600,"message":"Request id required"}})"),
        "ping without id");
    expect_eq(
        reply_to(stand, R"({"jsonrpc":"2.0","id":1,"method":"notifications/initialized"})"),
        parse(R"({"jsonrpc":"2.0","id":1,"error":{"code":-32601,"message":"Method not found"}})"),
        "a notification with an id is a request");
}

TEST_CASE("handle: refuses an id that is neither text nor a whole number") {
    const char* const ids[] = {"1.5", "1e2", "true", "null", R"({"a":1})", "[1]"};
    const EndpointStand stand;

    for (const char* id : ids) {
        const std::string frame =
            std::string(R"({"jsonrpc":"2.0","method":"ping","id":)") + id + "}";
        const std::string expected = std::string(R"({"jsonrpc":"2.0","id":)") + id +
                                     R"(,"error":{"code":-32600,"message":"Invalid request id"}})";

        expect_eq(reply_to(stand, frame), parse(expected), id);
    }
}

TEST_CASE("handle: accepts text, negative and very large whole numbers as ids") {
    const char* const ids[] = {R"("abc")", R"("")", "0", "-7", "18446744073709551615"};
    const EndpointStand stand;

    for (const char* id : ids) {
        const std::string frame =
            std::string(R"({"jsonrpc":"2.0","method":"ping","id":)") + id + "}";
        const std::string expected =
            std::string(R"({"jsonrpc":"2.0","id":)") + id + R"(,"result":{}})";

        expect_eq(reply_to(stand, frame), parse(expected), id);
    }
}

TEST_CASE("handle: refuses a protocol version it does not speak and says which it does") {
    const EndpointStand stand;

    const Value reply = reply_to(
        stand,
        R"({"jsonrpc":"2.0","id":1,"method":"ping","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"1999-01-01"}}})");

    expect_eq(
        reply,
        parse(
            R"({"jsonrpc":"2.0","id":1,"error":{"code":-32022,"message":"Unsupported protocol version",)"
            R"("data":{"supported":["2026-07-28","2025-11-25","2025-06-18","2025-03-26"],"requested":"1999-01-01"}}})"),
        "reply");
}

TEST_CASE("handle: refuses an unsupported protocol version even in a notification") {
    const EndpointStand stand;

    const Value reply = reply_to(
        stand,
        R"({"jsonrpc":"2.0","method":"notifications/initialized","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"1999-01-01"}}})");

    expect_eq(
        text_member(member(reply, "error"), "message"), "Unsupported protocol version", "message");
    expect_eq(member(reply, "id"), Value(nullptr), "id");
}

TEST_CASE("handle: checks the shape of a request before its protocol version") {
    const EndpointStand stand;

    const Value reply = reply_to(
        stand,
        R"({"jsonrpc":"1.0","id":1,"method":"ping","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"1999-01-01"}}})");

    expect_eq(text_member(member(reply, "error"), "message"), "Invalid Request", "message");
}

TEST_CASE("handle: treats an empty or non-text protocol version as none") {
    const char* const params[] = {
        R"({"_meta":{"io.modelcontextprotocol/protocolVersion":""}})",
        R"({"_meta":{"io.modelcontextprotocol/protocolVersion":5}})",
        R"({"_meta":null})",
    };
    const EndpointStand stand;

    for (const char* value : params) {
        const std::string frame =
            std::string(R"({"jsonrpc":"2.0","id":1,"method":"ping","params":)") + value + "}";

        expect_eq(reply_to(stand, frame), parse(R"({"jsonrpc":"2.0","id":1,"result":{}})"), value);
    }
}

TEST_CASE("handle: a legacy client gets the plain result of ping") {
    const EndpointStand stand;

    expect_eq(
        reply_to(stand, R"({"jsonrpc":"2.0","id":1,"method":"ping"})"),
        parse(R"({"jsonrpc":"2.0","id":1,"result":{}})"),
        "legacy ping");
    expect_eq(
        reply_to(
            stand,
            R"({"jsonrpc":"2.0","id":1,"method":"ping","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2025-11-25"}}})"),
        parse(R"({"jsonrpc":"2.0","id":1,"result":{}})"),
        "legacy ping naming a legacy version");
}

TEST_CASE("handle: a modern client gets resultType complete in every result") {
    const EndpointStand stand;

    const Value ping = reply_to(stand, modern_frame("ping"));
    const Value list = reply_to(stand, modern_frame("tools/list"));

    expect_eq(member(ping, "result"), parse(R"({"resultType":"complete"})"), "ping");
    expect_eq(text_member(member(list, "result"), "resultType"), "complete", "tools/list");
}

TEST_CASE("handle: negotiates the protocol version for a legacy initialize") {
    const EndpointStand stand;

    const Value reply = reply_to(
        stand,
        R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}})");

    expect_eq(text_member(member(reply, "result"), "protocolVersion"), "2025-06-18", "version");
    expect_eq(
        text_member(member(member(reply, "result"), "serverInfo"), "name"), "Verify", "server");
}

TEST_CASE("handle: a modern client does not use initialize and a legacy one does not discover") {
    const EndpointStand stand;
    const char* const not_found =
        R"({"jsonrpc":"2.0","id":1,"error":{"code":-32601,"message":"Method not found"}})";

    expect_eq(
        reply_to(stand, modern_frame("initialize", R"(,"protocolVersion":"2025-11-25")")),
        parse(not_found),
        "initialize on the modern protocol");
    expect_eq(
        reply_to(stand, R"({"jsonrpc":"2.0","id":1,"method":"server/discover"})"),
        parse(not_found),
        "discovery on the legacy protocol");
}

TEST_CASE("handle: answers discovery to a modern client") {
    const EndpointStand stand;

    const Value reply = reply_to(stand, modern_frame("server/discover"));

    const Value& result = member(reply, "result");
    expect_eq(
        member(result, "supportedVersions"),
        parse(R"(["2026-07-28","2025-11-25","2025-06-18","2025-03-26"])"),
        "versions");
    expect_eq(text_member(result, "resultType"), "complete", "result type");
}

TEST_CASE("handle: lists the two tools for legacy and modern clients alike") {
    const EndpointStand stand;

    const Value legacy = reply_to(stand, R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
    const Value modern = reply_to(stand, modern_frame("tools/list"));

    expect_eq(items(member(member(legacy, "result"), "tools")).size(), 2U, "legacy tools");
    expect_eq(items(member(member(modern, "result"), "tools")).size(), 2U, "modern tools");
    expect(member(member(legacy, "result"), "resultType").is_null(), "no result type for legacy");
}

TEST_CASE("handle: rejects a method it does not have") {
    const EndpointStand stand;

    expect_eq(
        reply_to(stand, R"({"jsonrpc":"2.0","id":9,"method":"nope"})"),
        parse(R"({"jsonrpc":"2.0","id":9,"error":{"code":-32601,"message":"Method not found"}})"),
        "legacy");
    expect_eq(
        reply_to(stand, modern_frame("nope")),
        parse(R"({"jsonrpc":"2.0","id":1,"error":{"code":-32601,"message":"Method not found"}})"),
        "modern");
}

TEST_CASE("handle: maps protocol errors to the statuses of an HTTP transport") {
    struct Case {
        const char* label;
        std::string message;
        int status;
    };
    const Case cases[] = {
        {"ping", R"({"jsonrpc":"2.0","id":1,"method":"ping"})", 200},
        {"invalid request", R"({"jsonrpc":"1.0","id":1,"method":"ping"})", 400},
        {"unsupported version",
         R"({"jsonrpc":"2.0","id":1,"method":"ping","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"1999"}}})",
         400},
        {"request id required", R"({"jsonrpc":"2.0","method":"ping"})", 400},
        {"invalid id", R"({"jsonrpc":"2.0","id":1.5,"method":"ping"})", 400},
        {"notification", R"({"jsonrpc":"2.0","method":"notifications/initialized"})", 202},
        {"unknown method, legacy", R"({"jsonrpc":"2.0","id":1,"method":"nope"})", 200},
        {"unknown method, modern", modern_frame("nope"), 404},
        {"unknown tool",
         R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"nope"}})",
         200},
    };
    const EndpointStand stand;

    for (const Case& test : cases) {
        expect_eq(stand.rpc().handle(parse(test.message)).http_status, test.status, test.label);
    }
}

TEST_CASE("handle: rejects an unknown tool, however the call names it") {
    const char* const calls[] = {
        R"({"jsonrpc":"2.0","id":1,"method":"tools/call"})",
        R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{}})",
        R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"nope","arguments":{}}})",
        R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":5}})",
        R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"Review_Answer","arguments":{}}})",
    };
    const EndpointStand stand;

    for (const char* call : calls) {
        expect_eq(
            reply_to(stand, call),
            parse(R"({"jsonrpc":"2.0","id":1,"error":{"code":-32602,"message":"Unknown tool"}})"),
            call);
    }
}

TEST_CASE("handle: routes get_review to its tool and adds resultType for a modern client") {
    const EndpointStand stand;

    const Value legacy = reply_to(
        stand,
        R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"get_review","arguments":{"job_id":"nope"}}})");
    const Value modern = reply_to(
        stand, modern_frame("tools/call", R"(,"name":"get_review","arguments":{"job_id":"nope"})"));

    expect_eq(member(member(legacy, "result"), "isError"), Value(true), "legacy is a tool error");
    expect(member(member(legacy, "result"), "resultType").is_null(), "no result type for legacy");
    expect_eq(
        text_member(member(modern, "result"), "resultType"), "complete", "modern result type");
}

TEST_CASE("handle: routes review_answer to its tool, which checks the arguments") {
    const EndpointStand stand;

    const Value reply = reply_to(
        stand,
        R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"review_answer","arguments":{"question":"q"}}})");

    expect_eq(member(member(reply, "result"), "isError"), Value(true), "tool error");
    expect_eq(stand.post().call_count(), 0U, "upstream calls");
}

TEST_CASE(
    "handle: reports a defect of the server as an internal error with the id of the request") {
    FakePost post;
    verify::services::ReviewPipeline pipeline(make_config(), post.function());
    verify::services::JobStore jobs(
        pipeline, std::chrono::milliseconds(0), []() -> std::chrono::steady_clock::time_point {
            throw std::runtime_error("clock broke");
        });
    const verify::endpoints::ReviewAnswerEndpoint review_answer(jobs);
    const verify::endpoints::GetReviewEndpoint get_review(jobs);
    const JsonRpcEndpoint rpc(review_answer, get_review);

    const std::optional<std::string> reply = rpc.handle_frame(
        R"({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"get_review","arguments":{"job_id":"x"}}})",
        false);

    require(reply.has_value(), "a reply was expected");
    expect_eq(
        parse(required(reply, "a reply")),
        parse(R"({"jsonrpc":"2.0","id":4,"error":{"code":-32603,"message":"Internal error"}})"),
        "reply");
}

}  // namespace
