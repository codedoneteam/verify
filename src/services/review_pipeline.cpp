#include "services/review_pipeline.hpp"

#include <chrono>
#include <ctime>
#include <exception>
#include <future>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string_view>
#include <syncstream>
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
        context.push_back(json::Object{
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
    std::osyncstream log(std::cerr);
    log << "Verify failure stage=" << models::stage_name(stage) << " code=" << code
        << " elapsed_s=" << elapsed.count();
    if (!detail.empty()) {
        log << " detail=\"" << detail << '"';
    }
    log << '\n';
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

/// Keeps provider failures attributed to the branch that produced them.
auto run_stage(models::Stage stage, auto&& action) {
    const auto started = std::chrono::steady_clock::now();
    try {
        return action();
    } catch (...) {
        report_failure(stage, started);
    }
}

}  // namespace

ReviewPipeline::ReviewPipeline(models::Config config, PostFunction post, Clock clock)
    : config_(std::move(config)),
      fable_(config_, post),
      open_ai_(config_, std::move(post)),
      clock_(std::move(clock)) {}

std::string ReviewPipeline::review(
    const models::ReviewInput& input, const StageObserver& on_stage) const {
    using models::Stage;

    json::Object critique_input = run_stage(Stage::Critique, [&] {
        json::Object document = base_input(input, clock_());
        document["answer"] = input.answer();
        return document;
    });
    on_stage(Stage::Critique);
    EvidenceRegistry unused_sources;
    const json::Object& document = critique_input;
    auto astra = std::async(std::launch::async, [this, &document] {
        return run_stage(Stage::Astra, [&] { return open_ai_.run(document, Stage::Astra); });
    });
    const std::string fable = run_stage(Stage::Critique, [&] {
        return fable_.run(
            Stage::Critique,
            config_.critique_prompt,
            document,
            unused_sources,
            /*use_web_tools=*/false);
    });
    const std::string astra_critique = astra.get();

    on_stage(Stage::Luna);
    critique_input["fable_critique"] = fable;
    critique_input["astra_critique"] = astra_critique;
    const std::string answer =
        run_stage(Stage::Luna, [&] { return open_ai_.run(critique_input, Stage::Luna); });

    on_stage(Stage::Validation);
    run_stage(Stage::Validation, [&] { require_known_urls(answer, EvidenceRegistry{}); });
    return answer;
}

}  // namespace verify::services
