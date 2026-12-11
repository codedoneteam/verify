#include "services/open_ai_stage.hpp"

#include <chrono>
#include <string_view>
#include <utility>

#include "models/failure.hpp"
#include "models/stage.hpp"
#include "services/responses_answer.hpp"

namespace verify::services {
namespace {

constexpr std::string_view kEndpoint = "https://api.openai.com/v1/responses";
constexpr int kMaxOutputTokens = 128000;

}

OpenAiStage::OpenAiStage(const models::Config& config, PostFunction post)
    : config_(config), post_(std::move(post)) {}

OpenAiStage::Result OpenAiStage::run(const json::Object& input) const {
    constexpr auto stage = models::Stage::Luna;
    const auto started = std::chrono::steady_clock::now();
    const json::Value response = post_(PostRequest{
        .provider = models::Provider::OpenAI,
        .stage = stage,
        .url = std::string(kEndpoint),
        .body = boost::json::serialize(build_request(input)),
        .headers =
            {
                "Content-Type: application/json",
                "Authorization: Bearer " + config_.openai_key,
            },
        .timeout = config_.stage_timeout,
    });

    Result result;
    result.answer = read_responses_answer(response, models::Provider::OpenAI, stage, started);
    bool searched = false;
    for (const json::Value& item : json::items(json::member(response, "output"))) {
        const json::Value& action = json::member(item, "action");
        if (json::text_member(item, "type") == "web_search_call" &&
            json::text_member(item, "status") == "completed" &&
            json::text_member(action, "type") == "search") {
            searched = true;
            for (const json::Value& source : json::items(json::member(action, "sources"))) {
                result.sources.add(
                    {.url = json::text_member(source, "url"),
                     .title = json::text_member(source, "title")});
            }
        }
        for (const json::Value& part : json::items(json::member(item, "content"))) {
            for (const json::Value& annotation : json::items(json::member(part, "annotations"))) {
                if (json::text_member(annotation, "type") == "url_citation") {
                    result.sources.add(
                        {.url = json::text_member(annotation, "url"),
                         .title = json::text_member(annotation, "title")});
                }
            }
        }
    }
    if (!searched) {
        throw models::Failure(stage, "SEARCH_NOT_PERFORMED", "OpenAI did not perform web search");
    }
    return result;
}

json::Object OpenAiStage::build_request(const json::Object& input) const {
    return {
        {"model", config_.luna_model},
        {"instructions", config_.luna_prompt},
        {"input", boost::json::serialize(input)},
        {"store", false},
        {"stream", true},
        {"max_output_tokens", kMaxOutputTokens},
        {"service_tier", "default"},
        {"reasoning", json::Object{{"effort", "low"}}},
        {"text", json::Object{{"verbosity", "low"}}},
        {"truncation", "disabled"},
        {"tools", json::Array{json::Object{{"type", "web_search"}}}},
        {"tool_choice", "required"},
        {"include", json::Array{"web_search_call.action.sources"}},
    };
}

}
