#include "models/provider.hpp"

namespace verify::models {

std::string_view provider_name(Provider provider) noexcept {
    switch (provider) {
        case Provider::Claude:
            return "Claude";
        case Provider::OpenAI:
            return "OpenAI";
    }
    return "unknown";
}

}  // namespace verify::models
