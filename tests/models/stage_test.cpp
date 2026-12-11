#include "models/stage.hpp"

#include "support/test.hpp"

namespace {

using mini_test::expect_eq;
using verify::models::Stage;
using verify::models::stage_name;

TEST_CASE("stage_name: names every stage the way MCP results and logs show it") {
    struct Case {
        Stage stage;
        const char* name;
    };
    const Case cases[] = {
        {Stage::Critique, "fable_critique"},
        {Stage::DeepSeek, "deepseek_critique"},
        {Stage::Gemini, "gemini_critique"},
        {Stage::Luna, "luna"},
        {Stage::Validation, "validation"},
    };

    for (const Case& test : cases) {
        expect_eq(stage_name(test.stage), test.name, test.name);
    }
}

TEST_CASE("stage_name: falls back to unknown for a value outside the enumeration") {
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): an invalid value is the point
    const Stage invalid = static_cast<Stage>(99);

    expect_eq(stage_name(invalid), "unknown", "stage 99");
}

}  // namespace
