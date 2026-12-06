#include "dto/tools_list_result.hpp"

#include <utility>

namespace verify::dto {
namespace {

// Both tools declare the `noauth` scheme: who may call them is decided by the tunnel, not here.
constexpr const char* kReviewAnswerTool =
    R"json({"name":"review_answer","description":"Only on explicit user request (???): )json"
    R"json(starts one paid review of the original question and answer. Fable and Astra )json"
    R"json(critique independently in parallel and Luna combines their critiques and )json"
    R"json(writes a short summary. No web search. If status is )json"
    R"json(pending, use get_review with job_id; do not start another review.",)json"
    R"json("inputSchema":{"type":"object","properties":{"question":{"type":"string"},)json"
    R"json("answer":{"type":"string"},"context":{"type":"array","items":{"type":"object",)json"
    R"json("properties":{"role":{"enum":["user","assistant"]},"content":{"type":"string"}},)json"
    R"json("required":["role","content"],"additionalProperties":false}},)json"
    R"json("context_complete":{"type":"boolean","default":true},)json"
    R"json("request_id":{"type":"string","maxLength":128}},"required":["question",)json"
    R"json("answer"],"additionalProperties":false},"annotations":{"readOnlyHint":false,)json"
    R"json("destructiveHint":false,"idempotentHint":false,"openWorldHint":true},)json"
    R"json("securitySchemes":[{"type":"noauth"}],)json"
    R"json("_meta":{"securitySchemes":[{"type":"noauth"}]}})json";

constexpr const char* kGetReviewTool =
    R"json({"name":"get_review","description":"Retrieve the result of an existing review )json"
    R"json(job and wait for it to finish. No new paid API calls. If pending, call again )json"
    R"json(immediately in the same turn with the same ID until completed or failed. If )json"
    R"json(completed, show answer only.","inputSchema":{"type":"object",)json"
    R"json("properties":{"job_id":{"type":"string"}},"required":["job_id"],)json"
    R"json("additionalProperties":false},"annotations":{"readOnlyHint":true,)json"
    R"json("destructiveHint":false,"idempotentHint":true,"openWorldHint":false},)json"
    R"json("securitySchemes":[{"type":"noauth"}],)json"
    R"json("_meta":{"securitySchemes":[{"type":"noauth"}]}})json";

}  // namespace

json::Object ToolsListResult::to_json() {
    json::Array tools{boost::json::parse(kReviewAnswerTool), boost::json::parse(kGetReviewTool)};
    return {{"tools", std::move(tools)}};
}

}  // namespace verify::dto
