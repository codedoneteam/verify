#include "services/responses_answer.hpp"

#include <iostream>
#include <syncstream>

#include "models/failure.hpp"
#include "services/read_usage.hpp"
#include "text/blank.hpp"

namespace verify::services {
namespace {


std::string answer_text(
    const json::Value& response,
    models::Stage stage,
    const std::string& name,
    const OutputTextSuffix& output_text_suffix) {
    std::string answer;
    for (const json::Value& item : json::items(json::member(response, "output"))) {
        if (json::text_member(item, "type") != "message") {
            continue;
        }
        for (const json::Value& part : json::items(json::member(item, "content"))) {
            const std::string type = json::text_member(part, "type");
            if (type == "refusal") {
                throw models::Failure(stage, "MODEL_REFUSAL", name + " declined the request");
            }
            if (type == "output_text") {
                const std::string block_text = json::text_member(part, "text");
                answer += block_text;
                if (output_text_suffix && !text::is_blank(block_text)) {
                    answer += output_text_suffix(part, block_text);
                }
            }
        }
    }
    return answer;
}

void log_summary(
    models::Stage stage,
    const models::Usage& usage,
    std::chrono::steady_clock::time_point started) {
    const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - started);
    std::osyncstream log(std::cerr);
    log << "Verify stage=" << models::stage_name(stage) << " elapsed_s=" << elapsed.count()
        << " input_tokens=" << usage.input_tokens << " output_tokens=" << usage.output_tokens;
    if (usage.web_searches != 0) {
        log << " web_searches=" << usage.web_searches;
    }
    log << '\n';
}

}

std::string read_responses_answer(
    const json::Value& response,
    models::Provider provider,
    models::Stage stage,
    std::chrono::steady_clock::time_point started,
    const OutputTextSuffix& output_text_suffix) {
    const std::string name(models::provider_name(provider));
    if (json::text_member(response, "status") != "completed") {
        throw models::Failure(stage, "INCOMPLETE_RESPONSE", name + " response not completed");
    }
    std::string answer = answer_text(response, stage, name, output_text_suffix);
    if (text::is_blank(answer)) {
        throw models::Failure(stage, "EMPTY_RESPONSE", name + " returned no final answer");
    }
    log_summary(stage, read_usage(json::member(response, "usage"), provider), started);
    return answer;
}

}
