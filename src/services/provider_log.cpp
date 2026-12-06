#include "services/provider_log.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string_view>
#include <syncstream>
#include <utility>

#include "json/access.hpp"
#include "models/provider.hpp"
#include "models/stage.hpp"
#include "text/log_text.hpp"

namespace verify::services {
namespace {

/// The reason is the longest field; the others are identifiers.
constexpr std::size_t kMaxReasonBytes = 500;
constexpr std::size_t kMaxFieldBytes = 100;
constexpr int kMillisecondDigits = 3;
/// The cost is logged to the millionth of a dollar.
constexpr double kCostScale = 1e6;
constexpr int kCostDigits = 6;

/// `2026-12-04T13:21:36.123Z`.
std::string format_utc(std::chrono::system_clock::time_point time) {
    const auto whole = std::chrono::time_point_cast<std::chrono::seconds>(time);
    const auto milliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(time - whole).count();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(whole);
    std::tm utc{};
    gmtime_r(&seconds, &utc);
    std::ostringstream text;
    text << std::put_time(&utc, "%Y-%m-%dT%H:%M:%S") << '.' << std::setw(kMillisecondDigits)
         << std::setfill('0') << milliseconds << 'Z';
    return text.str();
}

/// `0.028` for 0.028 and `12.5` for 12.5: fixed notation to the millionth, without trailing zeros.
std::string format_dollars(double dollars) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(kCostDigits) << dollars;
    std::string formatted = text.str();
    formatted.erase(formatted.find_last_not_of('0') + 1);
    if (formatted.back() == '.') {
        formatted.pop_back();
    }
    return formatted;
}

}  // namespace

ProviderLog::ProviderLog(
    std::filesystem::path path,
    std::vector<std::string> secrets,
    models::RateCard rates,
    Clock clock)
    : path_(std::move(path)),
      secrets_(std::move(secrets)),
      rates_(rates),
      clock_(std::move(clock)) {}

void ProviderLog::write(const ProviderRecord& record) const noexcept {
    if (path_.empty()) {
        return;
    }
    try {
        const std::string line = line_of(record);
        const std::scoped_lock lock(mutex_);
        std::ofstream file(path_, std::ios::app);
        file << line;
        file.flush();
        if (!file) {
            warn_once();
        }
    } catch (...) {
        warn_once();
    }
}

std::optional<double> ProviderLog::cost_of(const ProviderRecord& record) const {
    const std::optional<models::Rates>& rates =
        record.stage == models::Stage::Luna ? rates_.luna : rates_.of(record.provider);
    if (!rates) {
        return std::nullopt;
    }
    const double cost = std::round(rates->cost_of(record.usage) * kCostScale) / kCostScale;
    return cost > 0.0 ? std::optional<double>(cost) : std::nullopt;
}

std::string ProviderLog::line_of(const ProviderRecord& record) const {
    json::Object object{
        {"time", format_utc(clock_())},
        {"provider", std::string(models::provider_name(record.provider))},
        {"stage", std::string(models::stage_name(record.stage))},
        {"status", record.status},
        {"elapsed_ms", static_cast<std::int64_t>(record.elapsed.count())},
        {"outcome", record.code.empty() ? "ok" : "error"},
    };
    const auto add_text = [&](std::string_view key, const std::string& value, std::size_t limit) {
        if (!value.empty()) {
            object[key] = text::log_text(value, secrets_, limit);
        }
    };
    const auto add_number = [&](std::string_view key, std::uint64_t value) {
        if (value != 0) {
            object[key] = value;
        }
    };
    add_text("code", record.code, kMaxFieldBytes);
    add_text("error_type", record.error_type, kMaxFieldBytes);
    add_text("reason", record.reason, kMaxReasonBytes);
    add_text("request_id", record.request_id, kMaxFieldBytes);
    add_number("input_tokens", record.usage.input_tokens);
    add_number("output_tokens", record.usage.output_tokens);
    add_number("web_searches", record.usage.web_searches);
    if (record.usage_is_partial) {
        object["usage_partial"] = true;
    }
    std::string line = boost::json::serialize(object);
    if (const std::optional<double> cost = cost_of(record); cost) {
        // Boost.JSON writes 0.028 as 2.8E-2, which no one reading the log wants to see.
        line.pop_back();  // the closing brace
        line += R"(,"cost_usd":)" + format_dollars(*cost) + '}';
    }
    return line + '\n';
}

void ProviderLog::warn_once() const noexcept {
    if (warned_.exchange(true)) {
        return;
    }
    try {
        std::osyncstream(std::cerr)
            << "Verify log file cannot be written: " << path_.string() << '\n';
    } catch (...) {  // NOLINT(bugprone-empty-catch): there is no one left to tell
        // Nothing else can be done about a stderr that does not work.
    }
}

}  // namespace verify::services
