#include "json/access.hpp"

#include <cstdint>

#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using verify::json::items;
using verify::json::member;
using verify::json::text;
using verify::json::text_member;
using verify::json::unsigned_number;
using verify::json::Value;
using verify::test_support::parse;

TEST_CASE("member: returns the member of an object") {
    const Value object = parse(R"({"a":1,"b":"two"})");

    expect_eq(member(object, "a"), parse("1"), "a");
    expect_eq(member(object, "b"), parse(R"("two")"), "b");
}

TEST_CASE("member: returns null for a missing member and for a value that is not an object") {
    const char* const parents[] = {R"({"a":1})", "[1]", R"("text")", "5", "null", "true"};

    for (const char* parent : parents) {
        expect(member(parse(parent), "missing").is_null(), parent);
    }
}

TEST_CASE("text: returns the content of a string and an empty text for every other kind") {
    expect_eq(text(parse(R"("hello")")), "hello", "string");
    expect_eq(text(parse(R"("")")), "", "empty string");
    for (const char* other : {"5", "true", "null", "[]", R"({"a":"b"})"}) {
        expect_eq(text(parse(other)), "", other);
    }
}

TEST_CASE("text_member: reads a string member and gives an empty text for anything else") {
    const Value object = parse(R"({"s":"x","n":5,"o":{"s":"y"}})");

    expect_eq(text_member(object, "s"), "x", "string member");
    expect_eq(text_member(object, "n"), "", "number member");
    expect_eq(text_member(object, "o"), "", "object member");
    expect_eq(text_member(object, "missing"), "", "missing member");
    expect_eq(text_member(parse("[]"), "s"), "", "parent is not an object");
}

TEST_CASE("items: returns the elements of an array and an empty array for any other kind") {
    expect_eq(items(parse("[1,2,3]")).size(), 3U, "array");
    expect_eq(items(parse("[]")).size(), 0U, "empty array");
    for (const char* other : {"{}", R"("x")", "5", "null"}) {
        expect_eq(items(parse(other)).size(), 0U, other);
    }
}

TEST_CASE("unsigned_number: returns non-negative integers as they are") {
    struct Case {
        const char* json;
        std::uint64_t expected;
    };
    const Case cases[] = {
        {"0", 0},
        {"7", 7},
        {"9223372036854775807", 9223372036854775807ULL},
        {"9223372036854775808", 9223372036854775808ULL},
        {"18446744073709551615", 18446744073709551615ULL},
    };

    for (const Case& test : cases) {
        expect_eq(unsigned_number(parse(test.json)), test.expected, test.json);
    }
}

TEST_CASE(
    "unsigned_number: returns zero for negative numbers and for anything that is no integer") {
    const char* const values[] = {
        "-1", "-9223372036854775808", "2.5", "1e3", R"("5")", "true", "null", "[5]"};

    for (const char* value : values) {
        expect_eq(unsigned_number(parse(value)), 0U, value);
    }
}

}  // namespace
