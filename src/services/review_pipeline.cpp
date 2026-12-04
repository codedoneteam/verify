#include "services/review_pipeline.hpp"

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

/// The input every stage shares. It never contains the answer: the first pass must stay blind.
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

json::Object critique_input(
    const json::Object& base,
    const models::ReviewInput& input,
    const std::string& research,
    const EvidenceRegistry& evidence) {
    json::Object critique = base;
    critique["answer"] = input.answer();
    critique["independent_report"] = research;
    critique["evidence"] = evidence.to_json();
    return critique;
}

json::Object astra_input(
    const json::Object& base,
    const models::ReviewInput& input,
    const std::string& research,
    const std::string& critique,
    const EvidenceRegistry& evidence) {
    json::Object arbitration = base;
    arbitration["answer"] = input.answer();
    arbitration["independent_report"] = research;
    arbitration["critique"] = critique;
    arbitration["evidence"] = evidence.to_json();
    return arbitration;
}

void log_failure(models::Stage stage, std::string_view code) {
    std::cerr << "Verify failure stage=" << models::stage_name(stage) << " code=" << code << '\n';
}

}  // namespace

ReviewPipeline::ReviewPipeline(models::Config config, PostFunction post, Clock clock)
    : config_(std::move(config)),
      fable_(config_, post),
      astra_(config_, std::move(post)),
      clock_(std::move(clock)) {}

std::string ReviewPipeline::review(
    const models::ReviewInput& input, const StageObserver& on_stage) const {
    models::Stage stage = models::Stage::Research;
    const auto enter = [&stage, &on_stage](models::Stage next) {
        stage = next;
        on_stage(next);
    };
    try {
        EvidenceRegistry evidence;
        const json::Object base = base_input(input, clock_());

        enter(models::Stage::Research);
        const std::string research = fable_.run(stage, config_.research_prompt, base, evidence);

        enter(models::Stage::Critique);
        const std::string critique = fable_.run(
            stage,
            config_.critique_prompt,
            critique_input(base, input, research, evidence),
            evidence);

        enter(models::Stage::Astra);
        const std::string answer =
            astra_.run(astra_input(base, input, research, critique, evidence));

        enter(models::Stage::Validation);
        require_known_urls(answer, evidence);
        return answer;
    } catch (const models::Failure& failure) {
        log_failure(failure.stage, failure.code);
        throw;
    } catch (const UpstreamError& error) {
        log_failure(stage, error.code);
        throw models::Failure(stage, error.code, error.what());
    } catch (const std::exception&) {
        log_failure(stage, "API_OR_PROTOCOL_ERROR");
        throw models::Failure(
            stage,
            "API_OR_PROTOCOL_ERROR",
            "Provider API, transport or response processing error; no automatic retry");
    }
}

}  // namespace verify::services
