#pragma once

#include <functional>
#include <initializer_list>
#include <string_view>

#include "services/evidence_registry.hpp"

namespace verify::services {






void require_known_urls(
    std::string_view text,
    std::initializer_list<std::reference_wrapper<const EvidenceRegistry>> registries);

}
