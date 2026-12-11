#include "support/temp_dir.hpp"

#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>

namespace verify::test_support {
namespace {

std::filesystem::path unique_path() {
    std::random_device device;
    std::ostringstream name;
    name << "verify-tests-" << std::hex << std::setfill('0') << std::setw(8) << device()
         << std::setw(8) << device();
    return std::filesystem::temp_directory_path() / name.str();
}

}  // namespace

TempDir::TempDir() : path_(unique_path()) {
    std::filesystem::create_directories(path_);
}

TempDir::~TempDir() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
}

void TempDir::write(const std::string& name, std::string_view content) const {
    std::ofstream file(path_ / name, std::ios::binary);
    file.write(content.data(), static_cast<std::streamsize>(content.size()));
}

}  // namespace verify::test_support
