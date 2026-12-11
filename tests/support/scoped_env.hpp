#pragma once

#include <optional>
#include <string>

namespace verify::test_support {

/// Sets or unsets an environment variable for the lifetime of the object and restores the previous
/// state afterwards, so that tests do not leak into each other.
class ScopedEnv {
public:
    /// With a value the variable is set; with std::nullopt it is removed.
    ScopedEnv(std::string name, const std::optional<std::string>& value);
    ~ScopedEnv();

    ScopedEnv(const ScopedEnv&) = delete;
    ScopedEnv& operator=(const ScopedEnv&) = delete;
    ScopedEnv(ScopedEnv&&) = delete;
    ScopedEnv& operator=(ScopedEnv&&) = delete;

private:
    std::string name_;
    std::optional<std::string> previous_;
};

}  // namespace verify::test_support
