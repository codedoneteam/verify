#include "services/review_pipeline.hpp"

#include <chrono>
#include <ctime>
#include <exception>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string_view>
#include <utility>

#include "models/failure.hpp"
#include "models/role.hpp"
#include "services/evidence_registry.hpp"
#include "services/final_url_check.hpp"
#include "services/upstream_error.hpp"

namespace verify::services {
namespace {

std::string format_utc(std::chrono::system_clock::time_point time) {
    const std::time_t seconds = std::chrono::system_clock::to_time_t(time);
    std::tm utc{};
    gmtime_r(&seconds, &utc);
    std::ostringstream text;
    text << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ");
    return text.str();
}

/// The input every stage shares: the question, what is known of its context, and the time.
json::Object base_input(
    const models::ReviewInput& input, std::chrono::system_clock::time_point as_of) {
    json::Array context;
    for (const models::ContextMessage& message : input.context()) {
        context.push_back(
            json::Object{
                {"role", models::role_name(message.role)},
                {"content", message.content},
            });
    }
    return {
        {"question", input.question()},
        {"context", std::move(context)},
        {"context_complete", input.context_complete()},
        {"as_of", format_utc(as_of)},
    };
}

/// What Claude gets: the shared input and the answer to check. It has found no source yet, so there
/// is no registry to hand over.
json::Object critique_input(const json::Object& base, const models::ReviewInput& input) {
    json::Object critique = base;
    critique["answer"] = input.answer();
    return critique;
}

json::Object astra_input(
    const json::Object& base,
    const models::ReviewInput& input,
    const std::string& critique,
    const EvidenceRegistry& evidence) {
    json::Object arbitration = base;
    arbitration["answer"] = input.answer();
    arbitration["critique"] = critique;
    arbitration["evidence"] = evidence.to_json();
    return arbitration;
}

/// Logs a failed review: where, why and how long the stage had run. `detail` is only given for a
/// provider failure, whose message never carries content; the message of a domain failure can (the
/// address of an unverified link), so it stays out of the log.
void log_failure(
    models::Stage stage,
    std::string_view code,
    std::chrono::steady_clock::time_point stage_started,
    std::string_view detail = {}) {
    const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - stage_started);
    std::cerr << "Verify failure stage=" << models::stage_name(stage) << " code=" << code
              << " elapsed_s=" << elapsed.count();
    if (!detail.empty()) {
        std::cerr << " detail=\"" << detail << '"';
    }
    std::cerr << '\n';
}

/// Called from a catch block: logs the exception being handled and throws it on as the failure of
/// the review.
[[noreturn]] void report_failure(
    models::Stage stage, std::chrono::steady_clock::time_point stage_started) {
    try {
        throw;
    } catch (const models::Failure& failure) {
        log_failure(failure.stage, failure.code, stage_started);
        throw;
    } catch (const UpstreamError& error) {
        log_failure(stage, error.code, stage_started, error.what());
        throw models::Failure(stage, error.code, error.what());
    } catch (const std::exception&) {
        log_failure(stage, "API_OR_PROTOCOL_ERROR", stage_started);
        throw models::Failure(
            stage,
            "API_OR_PROTOCOL_ERROR",
            "Provider API, transport or response processing error; no automatic retry");
    }
}

}  // namespace

ReviewPipeline::ReviewPipeline(models::Config config, PostFunction post, Clock clock)
    : config_(std::move(config)),
      fable_(config_, post),
      astra_(config_, std::move(post)),
      clock_(std::move(clock)) {}

std::string ReviewPipeline::review(
    const models::ReviewInput& input, const StageObserver& on_stage) const {
    models::Stage stage = models::Stage::Critique;
    auto stage_started = std::chrono::steady_clock::now();
    const auto enter = [&stage, &stage_started, &on_stage](models::Stage next) {
        stage = next;
        stage_started = std::chrono::steady_clock::now();
        on_stage(next);
    };
    try {
        EvidenceRegistry evidence;
        const json::Object base = base_input(input, clock_());

        enter(models::Stage::Critique);
        const std::string critique =
            fable_.run(stage, config_.critique_prompt, critique_input(base, input), evidence);

        enter(models::Stage::Astra);
        const std::string answer = astra_.run(astra_input(base, input, critique, evidence));

        enter(models::Stage::Validation);
        require_known_urls(answer, evidence);
        return answer;
    } catch (...) {
        report_failure(stage, stage_started);
    }
}

}  // namespace verify::services
