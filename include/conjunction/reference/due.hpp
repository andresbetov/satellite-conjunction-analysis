#pragma once

#include "conjunction/types.hpp"

#include <span>
#include <vector>

namespace conjunction::reference {

// One primary whose reference table should be fetched. The fetch is not this module.
struct DueRequest {
  CatalogNumber primary{};
  UtcTime start{};
  UtcTime stop{};
};

// Pure. Tables already in hand. A primary with an uncovered TCA sorts before one without.
[[nodiscard]] std::vector<DueRequest> due(
    std::span<const CatalogNumber> primaries,
    std::span<const CloseApproach> close_approaches,
    std::span<const ReferenceEphemeris> tables,
    UtcTime now);

}  // namespace conjunction::reference
