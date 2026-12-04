#include "dto/server_info.hpp"

#include <regex>
#include <string>

#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using verify::dto::ServerInfo;
using verify::json::Value;
using verify::test_support::parse;

TEST_CASE("ServerInfo: current names the server Verify") {
    expect_eq(ServerInfo::current().name, "Verify", "name");
}

TEST_CASE("ServerInfo: current reports a release version of the form major.minor.patch") {
    const std::string version = ServerInfo::current().version;

    expect(std::regex_match(version, std::regex(R"(\d+\.\d+\.\d+)")), version);
}

TEST_CASE("ServerInfo: to_json has exactly the name and the version") {
    const ServerInfo info{.name = "Name", .version = "1.2.3"};

    expect_eq(Value(info.to_json()), parse(R"({"name":"Name","version":"1.2.3"})"), "json");
}

}  // namespace
