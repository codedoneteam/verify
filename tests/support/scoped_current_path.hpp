#pragma once

#include <filesystem>

namespace verify::test_support {

/// Makes `directory` the working directory of the process until the object is destroyed, then
/// restores the previous one.
class ScopedCurrentPath {
public:
    explicit ScopedCurrentPath(const std::filesystem::path& directory);
    ~ScopedCurrentPath();

    ScopedCurrentPath(const ScopedCurrentPath&) = delete;
    ScopedCurrentPath& operator=(const ScopedCurrentPath&) = delete;
    ScopedCurrentPath(ScopedCurrentPath&&) = delete;
    ScopedCurrentPath& operator=(ScopedCurrentPath&&) = delete;

private:
    std::filesystem::path previous_;
};

}  // namespace verify::test_support
