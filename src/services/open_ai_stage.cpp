#include "services/open_ai_stage.hpp"

#include <chrono>
#include <iostream>
#include <string_view>
#include <syncstream>
#include <utility>

#include "models/failure.hpp"
#include "text/blank.hpp"

namespace verify::services {
namespace {

constexpr std::string_view kEndpoint = "https://api.openai.com/v1/responses";
constexpr int kMaxOutputTokens = 128000;

/// Joins the answer text of the response. Reasoning items are not part of the answer.
std::string answer_text(const json::Value& response, models::Stage stage) {
    std::string answer;
    for (const json::Value& item : json::items(json::member(response, "output"))) {
        if (json::text_member(item, "type") != "message") {
            continue;
        }
        for (const json::Value& part : json::items(json::member(item, "content"))) {
            const std::string type = json::text_member(part, "type");
            if (type == "refusal") {
                throw models::Failure(stage, "MODEL_REFUSAL", "OpenAI declined the request");
            }
            if (type == "output_text") {
                answer += json::text_member(part, "text");
            }
        }
    }
    return answer;
}

void log_summary(
    const json::Value& response,
    models::Stage stage,
    std::chrono::steady_clock::time_point started) {
    const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - started);
    const json::Value& usage = json::member(response, "usage");
    std::osyncstream(std::cerr) << "Verify stage=" << models::stage_name(stage)
                                << " elapsed_s=" << elapsed.count() << " input_tokens="
                                << json::unsigned_number(json::member(usage, "input_tokens"))
                                << " output_tokens="
                                << json::unsigned_number(json::member(usage, "output_tokens"))
                                << '\n';
}

}  // namespace

OpenAiStage::OpenAiStage(const models::Config& config, PostFunction post)
    : config_(config), post_(std::move(post)) {}

std::string OpenAiStage::run(const json::Object& input, models::Stage stage) const {
    const auto started = std::chrono::steady_clock::now();
    const json::Value response = post_(PostRequest{
        .provider = models::Provider::OpenAI,
        .stage = stage,
        .url = std::string(kEndpoint),
        .body = boost::json::serialize(build_request(input, stage)),
        .headers =
            {
                "Content-Type: application/json",
                "Authorization: Bearer " + config_.openai_key,
            },
        .timeout = config_.stage_timeout,
    });
    if (json::text_member(response, "status") != "completed") {
        throw models::Failure(stage, "INCOMPLETE_RESPONSE", "OpenAI response not completed");
    }
    std::string answer = answer_text(response, stage);
    if (text::is_blank(answer)) {
        throw models::Failure(stage, "EMPTY_RESPONSE", "OpenAI returned no final answer");
    }
    log_summary(response, stage, started);
    return answer;
}

json::Object OpenAiStage::build_request(const json::Object& input, models::Stage stage) const {
    const bool synthesis = stage == models::Stage::Luna;
    return {
        {"model", synthesis ? config_.luna_model : config_.openai_model},
        {"instructions", synthesis ? config_.luna_prompt : config_.openai_prompt},
        {"input", boost::json::serialize(input)},
        {"store", false},
        {"stream", true},
        {"max_output_tokens", kMaxOutputTokens},
        {"service_tier", synthesis ? "default" : "fast"},
        {"reasoning", json::Object{{"effort", "low"}}},
        {"text", json::Object{{"verbosity", "low"}}},
        {"truncation", "disabled"},
    };
}

}  // namespace verify::services
