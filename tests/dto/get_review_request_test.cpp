#include "dto/get_review_request.hpp"

#include "models/invalid_input.hpp"
#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using mini_test::expect_throws;
using verify::dto::GetReviewRequest;
using verify::models::InvalidInput;
using verify::test_support::parse;

TEST_CASE("GetReviewRequest: from_json reads the job id") {
    const GetReviewRequest request = GetReviewRequest::from_json(parse(R"({"job_id":"abc123"})"));

    expect_eq(request.job_id, "abc123", "job id");
}

TEST_CASE("GetReviewRequest: from_json accepts an empty job id; the store decides it is unknown") {
    const GetReviewRequest request = GetReviewRequest::from_json(parse(R"({"job_id":""})"));

    expect_eq(request.job_id, "", "job id");
}

TEST_CASE("GetReviewRequest: from_json rejects anything but an object with one string job_id") {
    struct Case {
        const char* label;
        const char* arguments;
    };
    const Case cases[] = {
        {"not an object", "[]"},
        {"text", R"("abc")"},
        {"null", "null"},
        {"no members", "{}"},
        {"job id not text", R"({"job_id":5})"},
        {"job id null", R"({"job_id":null})"},
        {"wrong member name", R"({"jobId":"abc"})"},
        {"extra member", R"({"job_id":"abc","extra":1})"},
    };

    for (const Case& test : cases) {
        expect_throws<InvalidInput>(
            [&] { static_cast<void>(GetReviewRequest::from_json(parse(test.arguments))); },
            "job_id must be a string",
            test.label);
    }
}

}  // namespace
