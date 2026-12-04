#pragma once

#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>

namespace verify::server {

/// The STDIO transport of MCP: one JSON-RPC message per line in, at most one line out per message.
/// stdout carries nothing but replies, so everything else must go to stderr.
class StdioServer {
public:
    /// Answers one frame; returns the line to send back, or nothing. `oversized` tells that the
    /// frame was longer than the limit and `frame` holds only its beginning.
    using Handler =
        std::function<std::optional<std::string>(const std::string& frame, bool oversized)>;

    /// Longest frame that is read whole. Longer ones are skipped to the end of the line, so a
    /// malformed or hostile line cannot exhaust memory.
    static constexpr std::size_t kDefaultMaxFrameBytes = std::size_t{2} * 1024 * 1024;

    /// Keeps references to the streams, which must outlive the server.
    StdioServer(
        std::istream& in,
        std::ostream& out,
        Handler handler,
        std::size_t max_frame_bytes = kDefaultMaxFrameBytes);

    /// Serves frames until the input ends or either stream fails. Each reply is flushed at once.
    void run();

private:
    struct Frame {
        std::string text;
        bool oversized;
    };

    [[nodiscard]] std::optional<Frame> read_frame();

    std::istream& in_;
    std::ostream& out_;
    Handler handler_;
    std::size_t max_frame_bytes_;
};

}  // namespace verify::server
