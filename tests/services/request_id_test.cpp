#include "services/request_id.hpp"

#include <string>

#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::services::request_id_of_header;

TEST_CASE("request_id_of_header: reads the id from the header of either provider") {
    struct Case {
        const char* label;
        const char* line;
        const char* id;
    };
    const Case cases[] = {
        {"Claude", "request-id: req_011Chgio3kTiLKnxrZW8E2Bv\r\n", "req_011Chgio3kTiLKnxrZW8E2Bv"},
        {"OpenAI", "x-request-id: 1f3a-bc.9_z\r\n", "1f3a-bc.9_z"},
        {"any letter case of the name", "X-Request-Id: abc123", "abc123"},
        {"no space after the colon", "request-id:abc", "abc"},
        {"blanks around the value", "request-id: \t abc \t\r\n", "abc"},
    };

    for (const Case& test : cases) {
        expect_eq(request_id_of_header(test.line), test.id, test.label);
    }
}

TEST_CASE("request_id_of_header: gives nothing for any other line") {
    struct Case {
        const char* label;
        const char* line;
    };
    const Case cases[] = {
        {"another header", "content-type: application/json\r\n"},
        {"a header that only ends like the name", "my-request-id: abc"},
        {"a header that only starts like the name", "request-ids: abc"},
        {"the status line", "HTTP/2 200 \r\n"},
        {"the blank line that ends the headers", "\r\n"},
        {"an empty line", ""},
        {"a line without a colon", "request-id abc"},
    };

    for (const Case& test : cases) {
        expect_eq(request_id_of_header(test.line), "", test.label);
    }
}

TEST_CASE("request_id_of_header: refuses a value that is not a plain id") {
    struct Case {
        const char* label;
        const char* line;
    };
    const Case cases[] = {
        {"no value", "request-id:\r\n"},
        {"only blanks", "request-id:   \r\n"},
        {"a space inside", "request-id: a b"},
        {"markup", "request-id: <script>"},
        {"a quote", "request-id: a\"b"},
        {"a second colon", "request-id: a:b"},
    };

    for (const Case& test : cases) {
        expect_eq(request_id_of_header(test.line), "", test.label);
    }
}

TEST_CASE("request_id_of_header: accepts an id of 100 characters and refuses one of 101") {
    expect_eq(
        request_id_of_header("request-id: " + std::string(100, 'a')),
        std::string(100, 'a'),
        "100 characters");
    expect_eq(request_id_of_header("request-id: " + std::string(101, 'a')), "", "101 characters");
}

}  // namespace
