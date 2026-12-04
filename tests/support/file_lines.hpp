#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace verify::test_support {

/// The lines of the file `path`, without their line ends. A file that does not exist has none.
[[nodiscard]] std::vector<std::string> file_lines(const std::filesystem::path& path);

}  // namespace verify::test_support
