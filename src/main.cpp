#include <exception>
#include <iostream>
#include <string_view>

#include "application.hpp"
#include "services/config_loader.hpp"
#include "version.hpp"

int main(int argc, char** argv) {  // NOLINT(misc-const-correctness): the standard form of main
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "Verify " << verify::kVersion << '\n';
        return 0;
    }
    try {
        verify::Application application(verify::services::load_config());
        application.run(std::cin, std::cout);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Verify startup error: " << error.what() << '\n';
        return 1;
    }
}
