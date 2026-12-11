#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace verify::test_support {

/// A new empty directory under the system temp directory that is removed with everything in it when
/// the object is destroyed.
class TempDir {
public:
    TempDir();
    ~TempDir();

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    TempDir(TempDir&&) = delete;
    TempDir& operator=(TempDir&&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

    /// Writes the file `name` of the directory with exactly `content`.
    void write(const std::string& name, std::string_view content) const;

private:
    std::filesystem::path path_;
};

}  // namespace verify::test_support
