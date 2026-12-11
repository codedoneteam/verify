#include "support/scoped_env.hpp"

#include <cstdlib>
#include <utility>

namespace verify::test_support {
namespace {

void assign(const std::string& name, const std::optional<std::string>& value) {
    if (value) {
        setenv(name.c_str(), value->c_str(), 1);
    } else {
        unsetenv(name.c_str());
    }
}

}  // namespace

ScopedEnv::ScopedEnv(std::string name, const std::optional<std::string>& value)
    : name_(std::move(name)) {
    if (const char* current = std::getenv(name_.c_str())) {
        previous_ = std::string(current);
    }
    assign(name_, value);
}

ScopedEnv::~ScopedEnv() {
    assign(name_, previous_);
}

}  // namespace verify::test_support
