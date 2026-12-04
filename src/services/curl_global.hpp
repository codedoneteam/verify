#pragma once

namespace verify::services {

/// Keeps libcurl's global state initialized for the lifetime of the object. Create one before the
/// first request and destroy it after the last one.
class CurlGlobal {
public:
    /// @throws std::runtime_error when libcurl cannot be initialized.
    CurlGlobal();
    ~CurlGlobal();

    CurlGlobal(const CurlGlobal&) = delete;
    CurlGlobal& operator=(const CurlGlobal&) = delete;
    CurlGlobal(CurlGlobal&&) = delete;
    CurlGlobal& operator=(CurlGlobal&&) = delete;
};

}  // namespace verify::services
