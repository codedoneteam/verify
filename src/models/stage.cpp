#include "models/stage.hpp"

namespace verify::models {

std::string_view stage_name(Stage stage) noexcept {
    switch (stage) {
        case Stage::Research:
            return "fable_research";
        case Stage::Critique:
            return "fable_critique";
        case Stage::Astra:
            return "astra";
        case Stage::Validation:
            return "validation";
    }
    return "unknown";
}

}  // namespace verify::models
