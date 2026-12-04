#include "server/stdio_server.hpp"

#include <cstddef>
#include <optional>
#include <sstream>
#include <streambuf>
#include <string>
#include <utility>
#include <vector>

#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_eq;
using verify::server::StdioServer;

/// A frame the handler received: its text and whether the transport flagged it as oversized.
using Seen = std::pair<std::string, bool>;

/// Serves `input` with a handler that logs every frame and answers with `reply(frame)`.
std::string serve(
    const std::string& input,
    std::vector<Seen>& seen,
    std::optional<std::string> (*reply)(const std::string&),
    std::size_t max_frame_bytes = StdioServer::kDefaultMaxFrameBytes) {
    std::istringstream in(input);
    std::ostringstream out;
    StdioServer server(
        in,
        out,
        [&seen, reply](const std::string& frame, bool oversized) {
            seen.emplace_back(frame, oversized);
            return reply(frame);
        },
        max_frame_bytes);

    server.run();

    return out.str();
}

std::optional<std::string> echo(const std::string& frame) {
    return "echo:" + frame;
}

std::optional<std::string> silent(const std::string&) {
    return std::nullopt;
}

TEST_CASE("StdioServer: run answers each line with one reply line") {
    std::vector<Seen> seen;

    const std::string output = serve("first\nsecond\n", seen, echo);

    expect_eq(output, "echo:first\necho:second\n", "output");
    expect_eq(seen.size(), 2U, "frames");
    expect_eq(seen[0].first, "first", "first frame");
    expect_eq(seen[1].first, "second", "second frame");
}

TEST_CASE("StdioServer: run handles a last line that has no newline") {
    std::vector<Seen> seen;

    const std::string output = serve("first\nlast", seen, echo);

    expect_eq(output, "echo:first\necho:last\n", "output");
    expect_eq(seen.size(), 2U, "frames");
}

TEST_CASE("StdioServer: run hands empty lines to the handler as empty frames") {
    std::vector<Seen> seen;

    const std::string output = serve("\n\na\n", seen, echo);

    expect_eq(output, "echo:\necho:\necho:a\n", "output");
    expect_eq(seen.size(), 3U, "frames");
}

TEST_CASE("StdioServer: run does nothing for an empty input") {
    std::vector<Seen> seen;

    const std::string output = serve("", seen, echo);

    expect_eq(output, "", "output");
    expect_eq(seen.size(), 0U, "frames");
}

TEST_CASE("StdioServer: run writes nothing when the handler has no reply") {
    std::vector<Seen> seen;

    const std::string output = serve("one\ntwo\n", seen, silent);

    expect_eq(output, "", "output");
    expect_eq(seen.size(), 2U, "frames are still handled");
}

TEST_CASE("StdioServer: run keeps a carriage return as part of the frame") {
    std::vector<Seen> seen;

    static_cast<void>(serve("windows\r\n", seen, echo));

    expect_eq(seen[0].first, "windows\r", "frame");
}

TEST_CASE("StdioServer: run reads a frame of exactly the limit whole") {
    std::vector<Seen> seen;

    static_cast<void>(serve("12345678\nok\n", seen, echo, 8));

    expect_eq(seen[0].first, "12345678", "frame");
    expect(!seen[0].second, "not oversized");
}

TEST_CASE("StdioServer: run flags a longer frame and skips the rest of its line") {
    std::vector<Seen> seen;

    const std::string output = serve("123456789012\nok\n", seen, echo, 8);

    expect_eq(seen.size(), 2U, "frames");
    expect(seen[0].second, "first frame is oversized");
    expect_eq(seen[0].first, "12345678", "only the beginning is kept");
    expect_eq(seen[1].first, "ok", "the next line is read normally");
    expect(!seen[1].second, "next frame is not oversized");
    expect_eq(output, "echo:12345678\necho:ok\n", "output");
}

TEST_CASE("StdioServer: run flags an oversized last line without a newline") {
    std::vector<Seen> seen;

    static_cast<void>(serve("123456789", seen, echo, 8));

    expect_eq(seen.size(), 1U, "frames");
    expect(seen[0].second, "oversized");
}

TEST_CASE("StdioServer: run reports an oversized last line even when nothing of it fits") {
    std::vector<Seen> seen;

    static_cast<void>(serve("abc", seen, echo, 0));

    expect_eq(seen.size(), 1U, "frames");
    expect(seen[0].second, "oversized");
    expect_eq(seen[0].first, "", "nothing of the line is kept");
}

TEST_CASE("StdioServer: run flushes every reply at once") {
    struct CountingBuffer : std::stringbuf {
        int syncs = 0;
        int sync() override {
            ++syncs;
            return std::stringbuf::sync();
        }
    };
    CountingBuffer buffer;
    std::ostream out(&buffer);
    std::istringstream in("a\nb\nc\n");
    StdioServer server(in, out, [](const std::string& frame, bool) { return echo(frame); });

    server.run();

    expect_eq(buffer.syncs, 3, "one flush per reply");
}

TEST_CASE("StdioServer: run stops when the output fails") {
    std::vector<Seen> seen;
    std::istringstream in("a\nb\nc\n");
    std::ostringstream out;
    out.setstate(std::ios::badbit);
    StdioServer server(in, out, [&seen](const std::string& frame, bool oversized) {
        seen.emplace_back(frame, oversized);
        return echo(frame);
    });

    server.run();

    expect_eq(seen.size(), 1U, "only the first frame was handled");
}

}  // namespace
