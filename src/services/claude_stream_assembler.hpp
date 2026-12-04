#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>

#include "json/access.hpp"
#include "models/usage.hpp"

namespace verify::services {

/// Rebuilds a complete Anthropic message from the events of a streamed response, including thinking
/// signatures, tool input and citations, so that it can be sent back unchanged to continue a turn.
class ClaudeStreamAssembler {
public:
    /// Feeds the next event. Unknown kinds of events are ignored; anything that would corrupt the
    /// message is not.
    /// @throws MalformedStream when the event is invalid or arrives out of order.
    void consume(const json::Value& event);

    /// Returns the assembled message.
    /// @throws MalformedStream when the stream ended before `message_stop`.
    [[nodiscard]] json::Value finish();

    /// What the events so far say the request used, also when the stream breaks off: the tokens of
    /// the latest usage report and at least as many web searches as the model has been seen to ask
    /// for. The output tokens are only a lower bound until `message_delta`, which comes last.
    [[nodiscard]] models::Usage usage() const;

private:
    void on_message_start(const json::Value& event);
    void on_block_start(const json::Value& event);
    void on_block_delta(const json::Value& event);
    void on_block_stop(const json::Value& event);
    void on_message_delta(const json::Value& event);
    void on_message_stop();
    void append_input_json(std::size_t index, const json::Value& delta);
    void merge_usage(const json::Value& usage);

    json::Object message_;
    json::Array blocks_;
    std::map<std::size_t, std::string> input_parts_;  ///< Partial tool input per open block.
    std::set<std::size_t> open_blocks_;
    std::uint64_t searches_asked_{0};  ///< `web_search` tool calls that have started.
    bool started_{false};
    bool finished_{false};
};

}  // namespace verify::services
