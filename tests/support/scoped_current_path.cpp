#include "support/scoped_current_path.hpp"

namespace verify::test_support {

ScopedCurrentPath::ScopedCurrentPath(const std::filesystem::path& directory)
    : previous_(std::filesystem::current_path()) {
    std::filesystem::current_path(directory);
}

ScopedCurrentPath::~ScopedCurrentPath() {
    std::error_code ignored;
    std::filesystem::current_path(previous_, ignored);
}

}  // namespace verify::test_support
