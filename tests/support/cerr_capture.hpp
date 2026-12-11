#pragma once

#include <sstream>
#include <streambuf>
#include <string>

namespace verify::test_support {

/// Collects everything written to std::cerr while the object lives, so that a test can look at the
/// diagnostics of the code under test and the test output stays quiet.
class CerrCapture {
public:
    CerrCapture();
    ~CerrCapture();

    CerrCapture(const CerrCapture&) = delete;
    CerrCapture& operator=(const CerrCapture&) = delete;
    CerrCapture(CerrCapture&&) = delete;
    CerrCapture& operator=(CerrCapture&&) = delete;

    /// Everything captured so far.
    [[nodiscard]] std::string text() const { return buffer_.str(); }

private:
    std::ostringstream buffer_;
    std::streambuf* previous_;
};

}  // namespace verify::test_support
