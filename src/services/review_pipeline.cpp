#include "services/review_pipeline.hpp"

#include <chrono>
#include <ctime>
#include <exception>
#include <future>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <syncstream>
#include <utility>

#include "models/failure.hpp"
#include "models/role.hpp"
#include "services/evidence_registry.hpp"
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
    } catch (...) {
        log_failure(stage, "API_OR_PROTOCOL_ERROR", stage_started);
        throw models::Failure(
            stage,
            "API_OR_PROTOCOL_ERROR",
            "Provider API, transport or response processing error");
    }
}


auto run_stage(models::Stage stage, auto&& action) {
    const auto started = std::chrono::steady_clock::now();
    try {
        return action();
    } catch (...) {
        report_failure(stage, started);
    }
}

auto run_model_stage(models::Stage stage, auto&& action) {
    return run_stage(stage, [&] {
        try {
            return action();
        } catch (...) {
            std::osyncstream(std::cerr)
                << "Verify retry stage=" << models::stage_name(stage) << " retry=1\n";
            return action();
        }
    });
}

}

ReviewPipeline::ReviewPipeline(models::Config config, PostFunction post, Clock clock)
    : config_(std::move(config)),
      fable_(config_, post),
      deepseek_(config_, post),
      gemini_(config_, post),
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
    const json::Object& document = critique_input;
    auto deepseek = std::async(std::launch::async, [this, &document] {
        return run_model_stage(Stage::DeepSeek, [&] { return deepseek_.run(document); });
    });
    auto gemini = std::async(std::launch::async, [this, &document] {
        return run_model_stage(Stage::Gemini, [&] { return gemini_.run(document); });
    });
    struct ClaudeResult {
        std::string critique;
        EvidenceRegistry sources;
    };
    auto claude = std::async(std::launch::async, [this, &document] {
        return run_model_stage(Stage::Critique, [&] {
            ClaudeResult result;
            result.critique =
                fable_.run(Stage::Critique, config_.critique_prompt, document, result.sources);
            return result;
        });
    });
    const auto collect = [](auto& future) -> std::optional<decltype(future.get())> {
        try {
            return future.get();
        } catch (...) {
            return std::nullopt;
        }
    };
    const auto deepseek_result = collect(deepseek);
    const auto gemini_result = collect(gemini);
    const auto claude_result = collect(claude);
    if (!deepseek_result && !gemini_result && !claude_result) {
        throw models::Failure(Stage::Critique, "ALL_CRITIQUES_FAILED", "All critiques failed");
    }
    std::string output;
    if (deepseek_result) {
        critique_input["deepseek_critique"] = deepseek_result->critique;
        critique_input["deepseek_sources"] = deepseek_result->sources.to_json();
        output += "## Критика DeepSeek\n\n" + deepseek_result->original_critique;
    }
    if (gemini_result) {
        critique_input["gemini_critique"] = gemini_result->critique;
        critique_input["gemini_sources"] = gemini_result->sources.to_json();
        if (!output.empty()) {
            output += "\n\n";
        }
        output += "## Критика Gemini\n\n" + gemini_result->critique;
    }
    if (claude_result) {
        critique_input["claude_critique"] = claude_result->critique;
        critique_input["claude_sources"] = claude_result->sources.to_json();
        if (!output.empty()) {
            output += "\n\n";
        }
        output += "## Критика Claude\n\n" + claude_result->critique;
    }
    on_stage(Stage::Luna);
    try {
        const OpenAiStage::Result result =
            run_model_stage(Stage::Luna, [&] { return open_ai_.run(critique_input); });
        output += "\n\n## Итоговый ответ Astra\n\n" + result.answer;
    } catch (const models::Failure&) {
        // The individual critiques remain useful when synthesis is unavailable.
    }
    on_stage(Stage::Validation);
    return output;
}

}
