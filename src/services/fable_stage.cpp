#include "services/fable_stage.hpp"

#include <cstddef>
#include <iostream>
#include <string_view>
#include <utility>

#include "models/failure.hpp"
#include "services/fable_response_reader.hpp"
#include "text/blank.hpp"

namespace verify::services {
namespace {

constexpr std::string_view kEndpoint = "https://api.anthropic.com/v1/messages";
constexpr std::string_view kApiVersion = "2023-06-01";
constexpr int kMaxOutputTokens = 128000;
/// Bounds the protocol loop and the memory of one stage, not the spending.
constexpr int kMaxApiResponses = 64;
constexpr std::size_t kMaxRequestBytes = std::size_t{96} * 1024 * 1024;

/// Tool types carry their release date, so comparing them as text orders the versions. From these
/// versions on the tool results must be returned in full: the evidence is built from them.
constexpr std::string_view kFirstFullInclusionSearchTool = "web_search_20260318";
constexpr std::string_view kFirstFullInclusionFetchTool = "web_fetch_20260318";

/// Decides what the stop reason of a response means. Returns true when the turn is paused and must
/// be continued, false when it is complete; a cut-off, a refusal or anything else is a failure.
bool is_paused(models::Stage stage, const json::Value& response) {
    const std::string reason = json::text_member(response, "stop_reason");
    if (reason == "pause_turn") {
        return true;
    }
    if (reason == "max_tokens") {
        throw models::Failure(stage, "TOKEN_LIMIT", "Fable hit output token limit");
    }
    if (reason == "refusal") {
        throw models::Failure(stage, "MODEL_REFUSAL", "Fable declined the request");
    }
    if (reason != "end_turn") {
        throw models::Failure(stage, "INCOMPLETE_RESPONSE", "Fable did not finish normally");
    }
    return false;
}

/// Continues a paused turn: the assistant's blocks go back exactly as received (they carry the
/// thinking signatures and encrypted data), together with the id of the tool container.
void extend_request(json::Object& request, const json::Value& response) {
    request.at("messages")
        .as_array()
        .push_back(
            json::Object{
                {"role", "assistant"},
                {"content", json::member(response, "content")},
            });
    const std::string container = json::text_member(json::member(response, "container"), "id");
    if (!container.empty()) {
        request["container"] = container;
    }
}

void log_summary(
    models::Stage stage,
    const FableResponseReader& reader,
    std::chrono::steady_clock::time_point started) {
    const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - started);
    std::cerr << "Verify stage=" << models::stage_name(stage) << " elapsed_s=" << elapsed.count()
              << " web_search_usage=" << reader.usage().web_searches
              << " successful_search_results=" << reader.successful_searches()
              << " input_tokens=" << reader.usage().input_tokens
              << " output_tokens=" << reader.usage().output_tokens << '\n';
}

/// Checks what the whole stage achieved and returns its report.
std::string finish(
    models::Stage stage,
    const FableResponseReader& reader,
    std::chrono::steady_clock::time_point started) {
    if (reader.usage().web_searches == 0 || reader.successful_searches() == 0) {
        throw models::Failure(
            stage,
            "WEB_SEARCH_REQUIRED",
            "No successful native Web Search with usage and result metadata in this stage");
    }
    if (text::is_blank(reader.report())) {
        throw models::Failure(stage, "EMPTY_RESPONSE", "Fable returned no report");
    }
    std::string report = reader.report();
    if (!reader.unavailable_documents().empty()) {
        report += "\nWeb Fetch limitations (some documents were unavailable): " +
                  boost::json::serialize(reader.unavailable_documents());
    }
    log_summary(stage, reader, started);
    return report;
}

}  // namespace

FableStage::FableStage(const models::Config& config, PostFunction post)
    : config_(config), post_(std::move(post)) {}

std::string FableStage::run(
    models::Stage stage,
    const std::string& system_prompt,
    const json::Object& input,
    EvidenceRegistry& evidence) const {
    const TimePoint started = std::chrono::steady_clock::now();
    const TimePoint deadline = started + config_.stage_timeout;
    json::Object request = build_request(system_prompt, input);
    FableResponseReader reader(stage, evidence);
    for (int response_count = 0; response_count < kMaxApiResponses; ++response_count) {
        const json::Value response = send(stage, request, deadline);
        reader.read(response);
        if (!is_paused(stage, response)) {
            return finish(stage, reader, started);
        }
        extend_request(request, response);
    }
    throw models::Failure(
        stage, "CONTINUATION_LIMIT", "Fable exceeded technical continuation limit");
}

json::Object FableStage::build_request(
    const std::string& system_prompt, const json::Object& input) const {
    json::Object search{{"type", config_.search_tool}, {"name", "web_search"}};
    json::Object fetch{
        {"type", config_.fetch_tool},
        {"name", "web_fetch"},
        {"citations", json::Object{{"enabled", true}}},
    };
    if (std::string_view(config_.search_tool) >= kFirstFullInclusionSearchTool) {
        search["response_inclusion"] = "full";
    }
    if (std::string_view(config_.fetch_tool) >= kFirstFullInclusionFetchTool) {
        fetch["response_inclusion"] = "full";
    }
    json::Object message{{"role", "user"}, {"content", boost::json::serialize(input)}};
    // No `max_uses`: the number of searches and fetches is not limited.
    return {
        {"model", config_.claude_model},
        {"max_tokens", kMaxOutputTokens},
        {"stream", true},
        {"output_config", json::Object{{"effort", "max"}}},
        {"system", system_prompt},
        {"messages", json::Array{std::move(message)}},
        {"tools", json::Array{std::move(search), std::move(fetch)}},
    };
}

json::Value FableStage::send(
    models::Stage stage, const json::Object& request, TimePoint deadline) const {
    const auto remaining = std::chrono::duration_cast<std::chrono::seconds>(
        deadline - std::chrono::steady_clock::now());
    if (remaining.count() <= 0) {
        throw models::Failure(stage, "TIMEOUT", "Fable stage exceeded technical time limit");
    }
    std::string body = boost::json::serialize(request);
    if (body.size() > kMaxRequestBytes) {
        throw models::Failure(
            stage, "REQUEST_TOO_LARGE", "Claude continuation exceeds technical request limit");
    }
    return post_(
        PostRequest{
            .provider = models::Provider::Claude,
            .url = std::string(kEndpoint),
            .body = std::move(body),
            .headers =
                {
                    "Content-Type: application/json",
                    "x-api-key: " + config_.anthropic_key,
                    "anthropic-version: " + std::string(kApiVersion),
                },
            .timeout = remaining,
        });
}

}  // namespace verify::services
