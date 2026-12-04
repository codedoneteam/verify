#include "support/json_builders.hpp"

#include <stdexcept>
#include <string>
#include <utility>

namespace verify::test_support {

json::Value parse(std::string_view text) {
    boost::system::error_code error;
    json::Value value = boost::json::parse(text, error);
    if (error) {
        throw std::logic_error("test bug: invalid JSON: " + std::string(text));
    }
    return value;
}

json::Object with(json::Object object, std::string_view key, json::Value value) {
    object[key] = std::move(value);
    return object;
}

json::Object without(json::Object object, std::string_view key) {
    object.erase(key);
    return object;
}

}  // namespace verify::test_support
