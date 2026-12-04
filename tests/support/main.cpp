#include "services/curl_global.hpp"
#include "support/test.hpp"

int main(int argc, char** argv) {  // NOLINT(misc-const-correctness, bugprone-exception-escape): the
                                   // standard form of main
    const verify::services::CurlGlobal curl;
    return mini_test::run(argc, argv);
}
