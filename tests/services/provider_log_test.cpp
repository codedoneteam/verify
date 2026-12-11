#include "services/provider_log.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "models/provider.hpp"
#include "models/rate_card.hpp"
#include "models/rates.hpp"
#include "models/stage.hpp"
#include "support/cerr_capture.hpp"
#include "support/file_lines.hpp"
#include "support/json_builders.hpp"
#include "support/manual_clock.hpp"
#include "support/temp_dir.hpp"
#include "support/test.hpp"

namespace {

using mini_test::expect;
using mini_test::expect_contains;
using mini_test::expect_eq;
using mini_test::require_eq;
using verify::json::member;
using verify::json::text_member;
using verify::models::Provider;
using verify::models::RateCard;
using verify::models::Rates;
using verify::models::Stage;
using verify::services::ProviderLog;
using verify::services::ProviderRecord;
using verify::test_support::CerrCapture;
using verify::test_support::file_lines;
using verify::test_support::ManualClock;
using verify::test_support::parse;
using verify::test_support::TempDir;

/// 2026-12-03T10:20:30Z, far from the real "now".
const std::chrono::system_clock::time_point kStart{std::chrono::seconds(1796293230)};

ProviderRecord failed_record(std::string reason) {
    ProviderRecord record;
    record.provider = Provider::Claude;
    record.stage = Stage::Critique;
    record.status = 400;
    record.code = "HTTP_400";
    record.reason = std::move(reason);
    return record;
}

TEST_CASE("ProviderLog: appends one line of JSON for each record, stamped by its clock") {
    const TempDir directory;
    const auto file = directory.path() / "verify.log";
    ManualClock<std::chrono::system_clock> clock(kStart + std::chrono::milliseconds(250));
    const ProviderLog log(file, {}, {}, clock.as_function());
    ProviderRecord success;
    success.provider = Provider::Claude;
    success.stage = Stage::Critique;
    success.status = 200;
    success.elapsed = std::chrono::milliseconds(1500);
    success.reason = "end_turn";
    success.request_id = "req_1";
    success.usage = {.input_tokens = 12, .output_tokens = 34, .web_searches = 2};
    ProviderRecord failure;
    failure.provider = Provider::OpenAI;
    failure.stage = Stage::Luna;
    failure.status = 429;
    failure.elapsed = std::chrono::milliseconds(80);
    failure.code = "CREDIT_EXHAUSTED";
    failure.error_type = "insufficient_quota";
    failure.reason = "You exceeded your current quota";
    failure.request_id = "x-9";

    log.write(success);
    clock.advance(std::chrono::seconds(2));
    log.write(failure);

    const std::vector<std::string> lines = file_lines(file);
    require_eq(lines.size(), std::size_t{2}, "one line for each record");
    expect_eq(
        lines[0],
        R"({"time":"2026-12-03T10:20:30.250Z","provider":"Claude","stage":"fable_critique","status":200,"elapsed_ms":1500,"outcome":"ok","reason":"end_turn","request_id":"req_1","input_tokens":12,"output_tokens":34,"web_searches":2})",
        "the success");
    expect_eq(
        lines[1],
        R"({"time":"2026-12-03T10:20:32.250Z","provider":"OpenAI","stage":"luna","status":429,"elapsed_ms":80,"outcome":"error","code":"CREDIT_EXHAUSTED","error_type":"insufficient_quota","reason":"You exceeded your current quota","request_id":"x-9"})",
        "the failure");
}

TEST_CASE("ProviderLog: leaves out what is empty or zero") {
    const TempDir directory;
    const auto file = directory.path() / "verify.log";
    const ManualClock<std::chrono::system_clock> clock(kStart);
    const ProviderLog log(file, {}, {}, clock.as_function());
    ProviderRecord record;
    record.provider = Provider::Claude;
    record.stage = Stage::Critique;
    record.code = "TIMEOUT";

    log.write(record);

    require_eq(file_lines(file).size(), std::size_t{1}, "one line");
    expect_eq(
        file_lines(file)[0],
        R"({"time":"2026-12-03T10:20:30.000Z","provider":"Claude","stage":"fable_critique","status":0,"elapsed_ms":0,"outcome":"error","code":"TIMEOUT"})",
        "the line");
}

/// The list prices of Fable and Astra, and the cheap ones of Haiku and Luna.
const RateCard kListPrices{
    .claude = Rates{8.0, 40.0, 10.0},
    .luna = Rates{8.0, 40.0, 0.0},
};
const RateCard kCheapPrices{
    .claude = Rates{0.10, 0.50, 10.0},
    .luna = Rates{0.10, 0.50, 0.0},
};

ProviderRecord used(Provider provider, verify::models::Usage usage) {
    ProviderRecord record;
    record.provider = provider;
    record.usage = usage;
    return record;
}

/// The line the log writes for `record`, or an empty text when it wrote none.
std::string line_for(const RateCard& rates, const ProviderRecord& record) {
    const TempDir directory;
    const auto file = directory.path() / "verify.log";
    const ProviderLog log(file, {}, rates);
    log.write(record);
    const std::vector<std::string> lines = file_lines(file);
    return lines.size() == 1 ? lines[0] : std::string();
}

TEST_CASE("ProviderLog: prices a request at the rates of its own provider") {
    const std::string claude = line_for(
        kListPrices,
        used(Provider::Claude, {.input_tokens = 1000, .output_tokens = 500, .web_searches = 2}));
    const std::string openai = line_for(
        kCheapPrices, used(Provider::OpenAI, {.input_tokens = 10'000, .output_tokens = 2000}));

    // 0.008 for the input, 0.02 for the output and 0.02 for the two searches.
    expect_eq(text_member(parse(claude), "provider"), "Claude", "the first line is Claude's");
    expect_eq(member(parse(claude), "cost_usd"), parse("0.048"), "Claude's cost");
    // 0.001 for the input and 0.001 for the output.
    expect_eq(text_member(parse(openai), "provider"), "OpenAI", "the second line is OpenAI's");
    expect_eq(member(parse(openai), "cost_usd"), parse("0.002"), "OpenAI's cost");
}

TEST_CASE("ProviderLog: writes the cost as a number after the tokens") {
    const std::string line =
        line_for(kListPrices, used(Provider::Claude, {.input_tokens = 1000, .output_tokens = 500}));

    expect_contains(line, R"("input_tokens":1000,"output_tokens":500,"cost_usd":0.028})", "line");
}

TEST_CASE("ProviderLog: writes the cost in fixed notation, never as an exponent") {
    struct Case {
        const char* label;
        const RateCard& rates;
        std::uint64_t input_tokens;
        const char* cost;
    };
    const Case cases[] = {
        {"a whole number of dollars", kListPrices, 1'000'000, R"("cost_usd":8})"},
        {"dollars and a half", kListPrices, 1'562'500, R"("cost_usd":12.5})"},
        {"thousands of dollars", kListPrices, 154'321'000'000, R"("cost_usd":1234568})"},
        {"ten cents", kListPrices, 12'500, R"("cost_usd":0.1})"},
        {"a thousandth", kListPrices, 125, R"("cost_usd":0.001})"},
        {"the least that is written", kCheapPrices, 10, R"("cost_usd":0.000001})"},
    };

    for (const Case& test : cases) {
        const std::string line =
            line_for(test.rates, used(Provider::Claude, {.input_tokens = test.input_tokens}));

        expect_contains(line, std::string(",") + test.cost, test.label);
    }
}

TEST_CASE("ProviderLog: rounds the cost to the millionth of a dollar") {
    const std::string line = line_for(
        kCheapPrices, used(Provider::Claude, {.input_tokens = 1'234'567, .output_tokens = 89'012}));

    // 0.1234567 + 0.044506 = 0.1679627
    expect_eq(member(parse(line), "cost_usd"), parse("0.167963"), "cost");
}

TEST_CASE("ProviderLog: prices a failed request by what its stream had counted") {
    ProviderRecord record = used(Provider::Claude, {.input_tokens = 50'000, .output_tokens = 1});
    record.status = 200;
    record.code = "TIMEOUT";

    const std::string line = line_for(kListPrices, record);

    expect_eq(text_member(parse(line), "outcome"), "error", "outcome");
    expect_eq(member(parse(line), "cost_usd"), parse("0.40004"), "cost");
}

TEST_CASE("ProviderLog: leaves the cost out for a provider whose rates are unknown") {
    const RateCard only_claude{.claude = Rates{8.0, 40.0, 10.0}};

    const std::string openai =
        line_for(only_claude, used(Provider::OpenAI, {.input_tokens = 1000, .output_tokens = 500}));
    const std::string claude =
        line_for(only_claude, used(Provider::Claude, {.input_tokens = 1000, .output_tokens = 500}));

    expect(!parse(openai).as_object().contains("cost_usd"), "no cost for OpenAI");
    expect(parse(claude).as_object().contains("cost_usd"), "a cost for Claude");
    expect(
        !parse(line_for({}, used(Provider::Claude, {.input_tokens = 1000})))
             .as_object()
             .contains("cost_usd"),
        "no cost without any rates");
}

TEST_CASE("ProviderLog: logs DeepSeek searches without borrowing another provider's rates") {
    ProviderRecord record = used(Provider::DeepSeek, {.input_tokens = 50, .web_searches = 2});
    record.stage = Stage::DeepSeek;
    const auto line = parse(line_for(kListPrices, record));

    expect_eq(text_member(line, "provider"), "DeepSeek", "provider");
    expect_eq(text_member(line, "stage"), "deepseek_critique", "stage");
    expect_eq(member(line, "web_searches"), parse("2"), "searches");
    expect(!line.as_object().contains("cost_usd"), "DeepSeek cost unavailable");
}

TEST_CASE("ProviderLog: leaves the cost out when nothing was used or it rounds to nothing") {
    struct Case {
        const char* label;
        verify::models::Usage usage;
    };
    const Case cases[] = {
        {"nothing used", {}},
        {"four tokens at ten cents a million", {.input_tokens = 4}},
    };

    for (const Case& test : cases) {
        const std::string line = line_for(kCheapPrices, used(Provider::Claude, test.usage));

        expect(!parse(line).as_object().contains("cost_usd"), test.label);
    }
}

TEST_CASE("ProviderLog: says that the tokens of a stream that broke off are a lower bound") {
    const TempDir directory;
    const auto file = directory.path() / "verify.log";
    const ManualClock<std::chrono::system_clock> clock(kStart);
    const ProviderLog log(file, {}, {}, clock.as_function());
    ProviderRecord record;
    record.provider = Provider::Claude;
    record.stage = Stage::Critique;
    record.status = 200;
    record.elapsed = std::chrono::milliseconds(3000);
    record.code = "TIMEOUT";
    record.reason = "Claude transport error: Timeout was reached";
    record.request_id = "req_9";
    record.usage = {.input_tokens = 29, .output_tokens = 2};
    record.usage_is_partial = true;

    log.write(record);

    require_eq(file_lines(file).size(), std::size_t{1}, "one line");
    expect_eq(
        file_lines(file)[0],
        R"({"time":"2026-12-03T10:20:30.000Z","provider":"Claude","stage":"fable_critique","status":200,"elapsed_ms":3000,"outcome":"error","code":"TIMEOUT","reason":"Claude transport error: Timeout was reached","request_id":"req_9","input_tokens":29,"output_tokens":2,"usage_partial":true})",
        "the line");
}

TEST_CASE("ProviderLog: puts the lower bound before the cost it makes an estimate of") {
    ProviderRecord record = used(Provider::Claude, {.input_tokens = 50'000, .output_tokens = 1});
    record.code = "TIMEOUT";
    record.usage_is_partial = true;

    const std::string line = line_for(kListPrices, record);

    expect_contains(line, R"("output_tokens":1,"usage_partial":true,"cost_usd":0.40004})", "line");
}

TEST_CASE("ProviderLog: counts a record without a code as a success") {
    const TempDir directory;
    const auto file = directory.path() / "verify.log";
    const ProviderLog log(file);

    log.write(ProviderRecord{});

    require_eq(file_lines(file).size(), std::size_t{1}, "one line");
    expect_eq(text_member(parse(file_lines(file)[0]), "outcome"), "ok", "outcome");
}

TEST_CASE("ProviderLog: keeps a record on one line whatever the reason says") {
    const TempDir directory;
    const auto file = directory.path() / "verify.log";
    const ProviderLog log(file);

    log.write(failed_record("line one\nline two \"quoted\" \\ backslash\r\nand a tab\t."));

    require_eq(file_lines(file).size(), std::size_t{1}, "one line");
    expect_eq(
        text_member(parse(file_lines(file)[0]), "reason"),
        R"(line one line two "quoted" \ backslash  and a tab .)",
        "the reason, on one line");
}

TEST_CASE("ProviderLog: never writes a secret, nor the tail of a key that a provider repeats") {
    const TempDir directory;
    const auto file = directory.path() / "verify.log";
    const ProviderLog log(file, {"the-anthropic-key", "the-openai-key-123"});

    log.write(failed_record(
        "bad key the-anthropic-key, or the-openai-key-123, or sk-proj-********************abcd"));

    require_eq(file_lines(file).size(), std::size_t{1}, "one line");
    expect_eq(
        text_member(parse(file_lines(file)[0]), "reason"),
        "bad key [redacted], or [redacted], or sk-[redacted]",
        "the reason");
}

TEST_CASE("ProviderLog: cuts the reason at 500 bytes and the identifiers at 100") {
    const TempDir directory;
    const auto file = directory.path() / "verify.log";
    const ProviderLog log(file);
    ProviderRecord record = failed_record(std::string(600, 'r'));
    record.request_id = std::string(150, 'i');

    log.write(record);

    require_eq(file_lines(file).size(), std::size_t{1}, "one line");
    const auto line = parse(file_lines(file)[0]);
    expect_eq(text_member(line, "reason"), std::string(497, 'r') + "...", "the reason");
    expect_eq(text_member(line, "request_id"), std::string(97, 'i') + "...", "the request id");
}

TEST_CASE("ProviderLog: creates the file with the first record and not before") {
    const TempDir directory;
    const auto file = directory.path() / "verify.log";

    const ProviderLog log(file);
    expect(!std::filesystem::exists(file), "no file before the first record");
    log.write(ProviderRecord{});

    expect(std::filesystem::exists(file), "a file after it");
}

TEST_CASE("ProviderLog: adds to what the file already holds") {
    const TempDir directory;
    directory.write("verify.log", "an older line\n");
    const auto file = directory.path() / "verify.log";
    const ProviderLog log(file);

    log.write(ProviderRecord{});

    const std::vector<std::string> lines = file_lines(file);
    require_eq(lines.size(), std::size_t{2}, "the old line and the new one");
    expect_eq(lines[0], "an older line", "the old line is untouched");
}

TEST_CASE("ProviderLog: does nothing without a path") {
    const CerrCapture log_of_errors;
    const ProviderLog log;

    log.write(failed_record("anything"));

    expect_eq(log_of_errors.text(), "", "nothing on stderr");
}

TEST_CASE("ProviderLog: says once on stderr that the file cannot be written, and goes on") {
    const CerrCapture errors;
    const TempDir directory;
    const auto file = directory.path() / "no-such-directory" / "verify.log";
    const ProviderLog log(file);

    log.write(ProviderRecord{});
    log.write(ProviderRecord{});

    const std::string text = errors.text();
    expect_eq(
        text,
        "Verify log file cannot be written: " + file.string() + "\n",
        "one message, with the path");
}

TEST_CASE("ProviderLog: keeps every line whole when several threads write at once") {
    const TempDir directory;
    const auto file = directory.path() / "verify.log";
    const ProviderLog log(file);
    constexpr std::size_t kThreads = 4;
    constexpr std::size_t kRecordsEach = 25;

    std::vector<std::thread> writers;
    writers.reserve(kThreads);
    for (std::size_t thread = 0; thread < kThreads; ++thread) {
        writers.emplace_back([&log, thread] {
            for (std::size_t index = 0; index < kRecordsEach; ++index) {
                ProviderRecord record;
                record.status = static_cast<int>(200 + thread);
                record.reason = std::string(300, static_cast<char>('a' + thread));
                log.write(record);
            }
        });
    }
    for (std::thread& writer : writers) {
        writer.join();
    }

    const std::vector<std::string> lines = file_lines(file);
    require_eq(lines.size(), kThreads * kRecordsEach, "one line for each record");
    for (const std::string& line : lines) {
        const auto record = parse(line);
        const std::string reason = text_member(record, "reason");
        expect_eq(reason.size(), std::size_t{300}, "a whole reason");
        expect(reason.find_first_not_of(reason.front()) == std::string::npos, "one writer's text");
    }
}

TEST_CASE("ProviderLog: promises not to throw") {
    static_assert(
        noexcept(std::declval<const ProviderLog&>().write(std::declval<const ProviderRecord&>())));
}

}  // namespace
