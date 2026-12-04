#include "server/stdio_server.hpp"

#include <istream>
#include <ostream>
#include <utility>

namespace verify::server {

StdioServer::StdioServer(
    std::istream& in, std::ostream& out, Handler handler, std::size_t max_frame_bytes)
    : in_(in), out_(out), handler_(std::move(handler)), max_frame_bytes_(max_frame_bytes) {}

void StdioServer::run() {
    while (const std::optional<Frame> frame = read_frame()) {
        if (const std::optional<std::string> reply = handler_(frame->text, frame->oversized)) {
            out_ << *reply << '\n' << std::flush;
        }
        if (!in_ || !out_) {
            break;
        }
    }
}

/// Reads up to the next newline. The end of the input counts as the end of a line, but only when
/// something was read; otherwise there is no frame left.
std::optional<StdioServer::Frame> StdioServer::read_frame() {
    Frame frame{.text = {}, .oversized = false};
    char character = 0;
    while (in_.get(character) && character != '\n') {
        if (frame.text.size() < max_frame_bytes_) {
            frame.text.push_back(character);
        } else {
            frame.oversized = true;
        }
    }
    if (!in_ && frame.text.empty() && !frame.oversized) {
        return std::nullopt;
    }
    return frame;
}

}  // namespace verify::server
