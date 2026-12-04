#include "support/file_lines.hpp"

#include <fstream>

namespace verify::test_support {

std::vector<std::string> file_lines(const std::filesystem::path& path) {
    std::ifstream in(path);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);) {
        lines.push_back(line);
    }
    return lines;
}

}  // namespace verify::test_support
