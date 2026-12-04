#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "models/rate_card.hpp"
#include "services/provider_record.hpp"

namespace verify::services {

/// The log file `verify.log`: one line of JSON for every request to a provider, answered or not,
/// with the HTTP status, the reason, how long it took, the tokens it used and, when the rates of
/// the provider are known, what that is worth in US dollars.
///
/// A line never holds a question, an answer, a context or a key. The reason of a failure is the
/// message of the provider, cleaned of keys and cut to 500 bytes; a provider can still quote part
/// of a request in it, so the file belongs to whoever runs the server.
///
/// Thread-safe. The file is opened for every line, so rotating it needs no signal.
class ProviderLog {
public:
    using Clock = std::function<std::chrono::system_clock::time_point()>;

    /// A log that appends to `path`; with an empty path `write` does nothing. The texts in
    /// `secrets` never reach the file, and `rates` price what a request used.
    explicit ProviderLog(
        std::filesystem::path path = {},
        std::vector<std::string> secrets = {},
        models::RateCard rates = {},
        Clock clock = [] { return std::chrono::system_clock::now(); });

    ProviderLog(const ProviderLog&) = delete;
    ProviderLog& operator=(const ProviderLog&) = delete;
    ProviderLog(ProviderLog&&) = delete;
    ProviderLog& operator=(ProviderLog&&) = delete;
    ~ProviderLog() = default;

    /// Appends `record` as one line. Never throws: a log that cannot be written must not fail a
    /// review, so the first failure is only reported on stderr.
    void write(const ProviderRecord& record) const noexcept;

private:
    [[nodiscard]] std::string line_of(const ProviderRecord& record) const;
    /// What the record's usage is worth, rounded; empty when the rates are unknown or it is free.
    [[nodiscard]] std::optional<double> cost_of(const ProviderRecord& record) const;
    void warn_once() const noexcept;

    std::filesystem::path path_;
    std::vector<std::string> secrets_;
    models::RateCard rates_;
    Clock clock_;
    mutable std::mutex mutex_;
    mutable std::atomic<bool> warned_{false};
};

}  // namespace verify::services
