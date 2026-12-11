#include "models/stage.hpp"

namespace verify::models {

std::string_view stage_name(Stage stage) noexcept {
    switch (stage) {
        case Stage::Critique:
            return "fable_critique";
        case Stage::DeepSeek:
            return "deepseek_critique";
        case Stage::Gemini:
            return "gemini_critique";
        case Stage::Luna:
            return "luna";
        case Stage::Validation:
            return "validation";
    }
    return "unknown";
}

}
