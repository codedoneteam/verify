#include "support/cerr_capture.hpp"

#include <iostream>

namespace verify::test_support {

CerrCapture::CerrCapture() : previous_(std::cerr.rdbuf(buffer_.rdbuf())) {}

CerrCapture::~CerrCapture() {
    std::cerr.rdbuf(previous_);
}

}  // namespace verify::test_support
