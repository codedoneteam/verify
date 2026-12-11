#pragma once

#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>

namespace verify::server {



class StdioServer {
public:


    using Handler =
        std::function<std::optional<std::string>(const std::string& frame, bool oversized)>;



    static constexpr std::size_t kDefaultMaxFrameBytes = std::size_t{2} * 1024 * 1024;


    StdioServer(
        std::istream& in,
        std::ostream& out,
        Handler handler,
        std::size_t max_frame_bytes = kDefaultMaxFrameBytes);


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

}
