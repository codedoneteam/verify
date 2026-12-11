#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>

#include "json/access.hpp"
#include "models/usage.hpp"

namespace verify::services {



class ClaudeStreamAssembler {
public:



    void consume(const json::Value& event);



    [[nodiscard]] json::Value finish();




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
    std::map<std::size_t, std::string> input_parts_;
    std::set<std::size_t> open_blocks_;
    std::uint64_t searches_asked_{0};
    bool started_{false};
    bool finished_{false};
};

}
