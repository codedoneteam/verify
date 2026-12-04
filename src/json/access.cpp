#include "json/access.hpp"

namespace verify::json {

const Value& member(const Value& parent, std::string_view key) {
    static const Value missing;
    if (const Object* object = parent.if_object()) {
        if (const Value* found = object->if_contains(key)) {
            return *found;
        }
    }
    return missing;
}

std::string text(const Value& value) {
    if (const boost::json::string* string = value.if_string()) {
        return std::string(*string);
    }
    return {};
}

std::string text_member(const Value& parent, std::string_view key) {
    return text(member(parent, key));
}

const Array& items(const Value& value) {
    static const Array no_items;
    if (const Array* array = value.if_array()) {
        return *array;
    }
    return no_items;
}

std::uint64_t unsigned_number(const Value& value) noexcept {
    if (value.is_uint64()) {
        return value.as_uint64();
    }
    if (value.is_int64() && value.as_int64() >= 0) {
        return static_cast<std::uint64_t>(value.as_int64());
    }
    return 0;
}

}  // namespace verify::json
