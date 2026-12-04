#include "services/open_ai_stream_assembler.hpp"

#include "services/malformed_stream.hpp"
#include "support/json_builders.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using mini_test::expect_throws;
using verify::services::MalformedStream;
using verify::services::OpenAiStreamAssembler;
using verify::test_support::parse;

constexpr const char* kCompleted =
    R"({"type":"response.completed","response":{"status":"completed"}})";

TEST_CASE("OpenAiStreamAssembler: finish returns the response of the completed event") {
    OpenAiStreamAssembler assembler;

    assembler.consume(parse(kCompleted));

    expect_eq(assembler.finish(), parse(R"({"status":"completed"})"), "response");
}

TEST_CASE("OpenAiStreamAssembler: consume ignores every other kind of event") {
    OpenAiStreamAssembler assembler;

    assembler.consume(parse(R"({"type":"response.created","response":{"status":"in_progress"}})"));
    assembler.consume(parse(R"({"type":"response.output_text.delta","delta":"x"})"));
    assembler.consume(parse(kCompleted));

    expect_eq(assembler.finish(), parse(R"({"status":"completed"})"), "response");
}

TEST_CASE("OpenAiStreamAssembler: consume refuses a second completion") {
    OpenAiStreamAssembler assembler;
    assembler.consume(parse(kCompleted));

    expect_throws<MalformedStream>(
        [&] { assembler.consume(parse(kCompleted)); },
        "Invalid or incomplete",
        "second completion");
}

TEST_CASE("OpenAiStreamAssembler: consume refuses a completion without a response object") {
    OpenAiStreamAssembler assembler;

    expect_throws<MalformedStream>(
        [&] { assembler.consume(parse(R"({"type":"response.completed","response":"x"})")); },
        "Invalid or incomplete",
        "response as text");
}

TEST_CASE("OpenAiStreamAssembler: finish refuses a stream that never completed") {
    OpenAiStreamAssembler assembler;
    assembler.consume(parse(R"({"type":"response.created","response":{}})"));

    expect_throws<MalformedStream>(
        [&] { static_cast<void>(assembler.finish()); }, "Invalid or incomplete", "no completion");
}

}  // namespace
