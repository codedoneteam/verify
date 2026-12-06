#pragma once

// A minimal C++20 test runner with no dependencies: named test cases, expectations that print the
// actual and the expected value with the source location, name filtering and shuffling.
//
//   #include "support/test.hpp"
//
//   TEST_CASE("parse_port: rejects a port above 65535") {
//       mini_test::expect_eq(parse_port("70000"), std::nullopt, "port out of range");
//   }
//
//   // main.cpp, once per executable:
//   int main(int argc, char** argv) { return mini_test::run(argc, argv); }
//
// The executable accepts: --list, --filter TEXT (repeatable), --shuffle[=SEED], -v, --help.
// Exit code: 0 all tests passed, 1 a test failed, 2 bad usage or no test matched the filter.
//
// Assertions must be called from the thread that runs the test: the failures are collected in a
// process-wide list that is not synchronized.

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <optional>
#include <random>
#include <ranges>
#include <ratio>
#include <source_location>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace mini_test {

using Location = std::source_location;

/// One failed expectation.
struct Failure {
    std::string message;
    Location where;
};

/// Thrown by require and require_eq to stop the running test; the failure is already recorded.
struct Abort {};

namespace detail {

struct TestCase {
    std::string name;
    void (*body)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

/// The failures of the test that is running now.
inline std::vector<Failure>& failures() {
    static std::vector<Failure> current;
    return current;
}

inline void record(std::string message, Location where) {
    failures().push_back({std::move(message), where});
}

template <class T>
struct IsDuration : std::false_type {};

template <class Rep, class Period>
struct IsDuration<std::chrono::duration<Rep, Period>> : std::true_type {};

/// The unit of a std::chrono period: "s", "ms", ... or "x num/den s" for an unusual one.
template <class Period>
std::string unit_of() {
    if constexpr (std::ratio_equal_v<Period, std::ratio<1>>) {
        return "s";
    } else if constexpr (std::ratio_equal_v<Period, std::milli>) {
        return "ms";
    } else if constexpr (std::ratio_equal_v<Period, std::micro>) {
        return "us";
    } else if constexpr (std::ratio_equal_v<Period, std::nano>) {
        return "ns";
    } else if constexpr (std::ratio_equal_v<Period, std::ratio<60>>) {
        return "min";
    } else if constexpr (std::ratio_equal_v<Period, std::ratio<3600>>) {
        return "h";
    } else {
        return "x " + std::to_string(Period::num) + "/" + std::to_string(Period::den) + " s";
    }
}

template <class T>
concept Streamable = requires(std::ostream& out, const T& value) { out << value; };

template <class T>
concept StringLike = std::is_convertible_v<const T&, std::string_view>;

/// The integer types that std::cmp_equal accepts (it rejects bool and the character types).
template <class T>
concept StandardInteger =
    std::is_integral_v<T> && !std::is_same_v<T, bool> && !std::is_same_v<T, char> &&
    !std::is_same_v<T, wchar_t> && !std::is_same_v<T, char8_t> && !std::is_same_v<T, char16_t> &&
    !std::is_same_v<T, char32_t>;

/// A readable rendering of `value` for a failure message.
template <class T>
std::string describe(const T& value) {
    using Plain = std::remove_cvref_t<T>;
    if constexpr (std::is_same_v<Plain, std::nullptr_t>) {
        return "nullptr";
    } else if constexpr (std::is_same_v<Plain, std::nullopt_t>) {
        return "nullopt";
    } else if constexpr (std::is_same_v<Plain, bool>) {
        return value ? "true" : "false";
    } else if constexpr (StringLike<Plain>) {
        return '"' + std::string(std::string_view(value)) + '"';
    } else if constexpr (IsDuration<Plain>::value) {
        return std::to_string(value.count()) + " " + unit_of<typename Plain::period>();
    } else if constexpr (requires {
                             value.has_value();
                             *value;
                         }) {
        return value.has_value() ? "some(" + describe(*value) + ")" : "nullopt";
    } else if constexpr (requires {
                             value.first;
                             value.second;
                         }) {
        return "(" + describe(value.first) + ", " + describe(value.second) + ")";
    } else if constexpr (Streamable<Plain>) {
        std::ostringstream out;
        out << value;
        return out.str();
    } else if constexpr (std::ranges::range<Plain>) {
        std::string text = "[";
        bool first = true;
        for (const auto& item : value) {
            text += first ? "" : ", ";
            text += describe(item);
            first = false;
        }
        return text + "]";
    } else if constexpr (std::is_enum_v<Plain>) {
        return describe(static_cast<std::underlying_type_t<Plain>>(value));
    } else {
        return "<unprintable>";
    }
}

/// operator== with two safeguards: integers of different signs are compared by value, and two
/// string-like operands are compared by content (never by pointer).
template <class Actual, class Expected>
bool equal(const Actual& actual, const Expected& expected) {
    if constexpr (StandardInteger<Actual> && StandardInteger<Expected>) {
        return std::cmp_equal(actual, expected);
    } else if constexpr (StringLike<Actual> && StringLike<Expected>) {
        return std::string_view(actual) == std::string_view(expected);
    } else {
        return actual == expected;
    }
}

inline std::string with_what(std::string text, std::string_view what) {
    if (!what.empty()) {
        text += ": ";
        text += what;
    }
    return text;
}

}  // namespace detail

/// Records a failure unless `condition` holds. Prefer expect_eq: it prints both values.
inline void expect(bool condition, std::string_view what, Location where = Location::current()) {
    if (!condition) {
        detail::record("expectation failed: " + std::string(what), where);
    }
}

/// Records a failure unless `actual == expected`.
template <class Actual, class Expected>
void expect_eq(
    const Actual& actual,
    const Expected& expected,
    std::string_view what = {},
    Location where = Location::current()) {
    if (!detail::equal(actual, expected)) {
        detail::record(
            detail::with_what("values differ", what) + "\n        actual:   " +
                detail::describe(actual) + "\n        expected: " + detail::describe(expected),
            where);
    }
}

/// Records a failure unless `text` contains `part`.
inline void expect_contains(
    std::string_view text,
    std::string_view part,
    std::string_view what = {},
    Location where = Location::current()) {
    if (text.find(part) == std::string_view::npos) {
        detail::record(
            detail::with_what("the text lacks the expected part", what) + "\n        text: " +
                detail::describe(text) + "\n        part: " + detail::describe(part),
            where);
    }
}

/// Records a failure unless `callable` throws an `Exception` whose what() contains `message_part`
/// (not checked when empty). `what` names the case in the failure message.
template <class Exception = std::exception, class Callable>
    requires std::derived_from<Exception, std::exception>
void expect_throws(
    Callable&& callable,
    std::string_view message_part = {},
    std::string_view what = {},
    Location where = Location::current()) {
    try {
        std::forward<Callable>(callable)();
    } catch (const std::exception& error) {
        if (dynamic_cast<const Exception*>(&error) == nullptr) {
            detail::record(
                detail::with_what("an exception of another type was thrown", what) +
                    "\n        what(): " + detail::describe(error.what()),
                where);
        } else if (std::string_view(error.what()).find(message_part) == std::string_view::npos) {
            detail::record(
                detail::with_what("the exception message lacks the expected part", what) +
                    "\n        message: " + detail::describe(error.what()) +
                    "\n        part:    " + detail::describe(message_part),
                where);
        }
        return;
    } catch (...) {
        detail::record(
            detail::with_what("an exception of an unknown type was thrown", what), where);
        return;
    }
    detail::record(detail::with_what("nothing was thrown, an exception was expected", what), where);
}

/// Like expect, but stops the test when the condition does not hold.
inline void require(bool condition, std::string_view what, Location where = Location::current()) {
    if (!condition) {
        detail::record("requirement failed: " + std::string(what), where);
        throw Abort{};
    }
}

/// Like expect_eq, but stops the test on a mismatch.
template <class Actual, class Expected>
void require_eq(
    const Actual& actual,
    const Expected& expected,
    std::string_view what = {},
    Location where = Location::current()) {
    const std::size_t before = detail::failures().size();
    expect_eq(actual, expected, what, where);
    if (detail::failures().size() != before) {
        throw Abort{};
    }
}

/// Runs `body` and returns the failures it recorded instead of failing the running test. For tests
/// of the assertions themselves.
template <class Callable>
std::vector<Failure> capture_failures(Callable&& body) {
    std::vector<Failure> saved;
    saved.swap(detail::failures());
    try {
        std::forward<Callable>(body)();
    } catch (const Abort&) {
        // the failure is already recorded
    }
    std::vector<Failure> captured;
    captured.swap(detail::failures());
    detail::failures().swap(saved);
    return captured;
}

/// Registers a test at static-initialization time (see TEST_CASE).
struct Registrar {
    Registrar(std::string name, void (*body)()) {
        detail::registry().push_back({std::move(name), body});
    }
};

#define MINI_TEST_JOIN_INNER(a, b) a##b
#define MINI_TEST_JOIN(a, b) MINI_TEST_JOIN_INNER(a, b)

/// Declares and registers a test; the braces that follow are its body. The description is the
/// test's name: "<unit>: <behavior>", so that --filter <unit> selects everything about the unit.
#define TEST_CASE(description)                                                          \
    static void MINI_TEST_JOIN(mini_test_body_, __LINE__)();                            \
    static const ::mini_test::Registrar MINI_TEST_JOIN(mini_test_registrar_, __LINE__){ \
        (description), &MINI_TEST_JOIN(mini_test_body_, __LINE__)};                     \
    static void MINI_TEST_JOIN(mini_test_body_, __LINE__)()

namespace detail {

struct Options {
    std::vector<std::string> filters;
    std::optional<std::uint32_t> shuffle_seed;
    bool list = false;
    bool verbose = false;
};

struct Parsed {
    Options options;
    std::optional<int> exit_code;  // set when the program must stop right away
};

inline void print_usage(std::ostream& out) {
    out << "usage: <tests> [--list] [--filter TEXT]... [--shuffle[=SEED]] [-v]\n"
           "  --filter TEXT     run only the tests whose name contains TEXT (repeatable)\n"
           "  --list            print the names of the selected tests and exit\n"
           "  --shuffle[=SEED]  run in random order; the seed is printed to repeat a failure\n"
           "  -v                print every test as it runs\n";
}

inline Parsed parse_options(int argc, char** argv) {
    Parsed parsed;
    const auto bad_usage = [&](const std::string& problem) {
        std::cerr << problem << "\n";
        print_usage(std::cerr);
        parsed.exit_code = 2;
    };
    for (int i = 1; i < argc && !parsed.exit_code; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_usage(std::cout);
            parsed.exit_code = 0;
        } else if (arg == "--list") {
            parsed.options.list = true;
        } else if (arg == "-v") {
            parsed.options.verbose = true;
        } else if (arg == "--filter") {
            if (i + 1 >= argc) {
                bad_usage("--filter needs a value");
            } else {
                parsed.options.filters.emplace_back(argv[++i]);
            }
        } else if (arg.starts_with("--filter=")) {
            parsed.options.filters.emplace_back(arg.substr(std::string_view("--filter=").size()));
        } else if (arg == "--shuffle") {
            parsed.options.shuffle_seed = std::random_device{}();
        } else if (arg.starts_with("--shuffle=")) {
            try {
                parsed.options.shuffle_seed = static_cast<std::uint32_t>(
                    std::stoul(std::string(arg.substr(std::string_view("--shuffle=").size()))));
            } catch (const std::exception&) {
                bad_usage("--shuffle needs a number as the seed");
            }
        } else {
            bad_usage("unknown argument: " + std::string(arg));
        }
    }
    return parsed;
}

/// The path of a source file as it is useful in a message: from "tests/" on, if it has that part.
inline std::string short_path(const char* path) {
    const std::string_view full = path;
    const std::size_t at = full.rfind("tests/");
    return std::string(at == std::string_view::npos ? full : full.substr(at));
}

inline void print_failures(const TestCase& test) {
    std::cout << "FAIL  " << test.name << "\n";
    for (const Failure& failure : failures()) {
        std::cout << "    ";
        if (failure.where.line() != 0) {
            std::cout << short_path(failure.where.file_name()) << ":" << failure.where.line()
                      << ": ";
        }
        std::cout << failure.message << "\n";
    }
}

inline long long milliseconds_since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - start)
        .count();
}

/// Runs one test and leaves its failures in failures().
inline void run_one(const TestCase& test) {
    failures().clear();
    try {
        test.body();
    } catch (const Abort&) {
        // the failure is already recorded
    } catch (const std::exception& error) {
        record(std::string("unexpected exception: ") + error.what(), Location{});
    } catch (...) {
        record("unexpected exception of an unknown type", Location{});
    }
}

}  // namespace detail

/// The body of main(): runs the registered tests selected by the command line.
inline int run(int argc, char** argv) {
    const detail::Parsed parsed = detail::parse_options(argc, argv);
    if (parsed.exit_code) {
        return *parsed.exit_code;
    }
    const detail::Options& options = parsed.options;

    std::vector<detail::TestCase> tests = detail::registry();
    std::ranges::sort(tests, {}, &detail::TestCase::name);
    const auto duplicate = std::ranges::adjacent_find(tests, {}, &detail::TestCase::name);
    if (duplicate != tests.end()) {
        std::cerr << "two tests are named \"" << duplicate->name << "\"\n";
        return 2;
    }
    std::erase_if(tests, [&](const detail::TestCase& test) {
        return !options.filters.empty() &&
               !std::ranges::any_of(options.filters, [&](const std::string& filter) {
                   return test.name.find(filter) != std::string::npos;
               });
    });
    if (options.list) {
        for (const detail::TestCase& test : tests) {
            std::cout << test.name << "\n";
        }
        return 0;
    }
    if (tests.empty()) {
        std::cerr << "no test matches the filter; nothing was run\n";
        return 2;
    }
    if (options.shuffle_seed) {
        std::ranges::shuffle(tests, std::mt19937{*options.shuffle_seed});
        std::cout << "shuffled with seed " << *options.shuffle_seed << "\n";
    }

    std::size_t failed = 0;
    const auto started = std::chrono::steady_clock::now();
    for (const detail::TestCase& test : tests) {
        const auto test_started = std::chrono::steady_clock::now();
        detail::run_one(test);
        if (!detail::failures().empty()) {
            ++failed;
            detail::print_failures(test);
        } else if (options.verbose) {
            std::cout << "ok    " << test.name << " (" << detail::milliseconds_since(test_started)
                      << " ms)\n";
        }
    }
    std::cout << (failed == 0 ? "all " : "") << tests.size() - failed << " passed";
    if (failed != 0) {
        std::cout << ", " << failed << " FAILED";
    }
    std::cout << " (" << tests.size() << " tests, " << detail::milliseconds_since(started)
              << " ms)\n";
    return failed == 0 ? 0 : 1;
}

}  // namespace mini_test
