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










class ProviderLog {
public:
    using Clock = std::function<std::chrono::system_clock::time_point()>;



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



    void write(const ProviderRecord& record) const noexcept;

private:
    [[nodiscard]] std::string line_of(const ProviderRecord& record) const;

    [[nodiscard]] std::optional<double> cost_of(const ProviderRecord& record) const;
    void warn_once() const noexcept;

    std::filesystem::path path_;
    std::vector<std::string> secrets_;
    models::RateCard rates_;
    Clock clock_;
    mutable std::mutex mutex_;
    mutable std::atomic<bool> warned_{false};
};

}
