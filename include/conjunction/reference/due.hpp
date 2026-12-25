#pragma once

#include "conjunction/types.hpp"

#include <span>
#include <vector>

namespace conjunction::reference {

struct DueRequest {
  CatalogNumber primary{};
  UtcTime start{};
  UtcTime stop{};
};

// Pure. No network and no files. Missing, older than 12 hours, or an uncovered TCA.
// An uncovered TCA sorts before a primary that is due only by age.
[[nodiscard]] std::vector<DueRequest> due(
    std::span<const CatalogNumber> primaries,
    std::span<const CloseApproach> close_approaches,
    std::span<const ReferenceEphemeris> tables,
    UtcTime now);

}  // namespace conjunction::reference
