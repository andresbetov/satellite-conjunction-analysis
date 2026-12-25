#pragma once

#include "conjunction/types.hpp"

#include <span>
#include <vector>

namespace conjunction::catalog {

enum class RefreshOutcome { applied, rejected };

// element_sets is the catalog to keep. On rejected, that is the previous catalog.
struct RefreshResult {
  std::vector<ElementSet> element_sets{};
  RefreshOutcome outcome{RefreshOutcome::rejected};
};

// Fetches later. This signature does not take a socket.
// A rejected refresh keeps the previous element sets and removes no close approach.
[[nodiscard]] RefreshResult refresh(std::span<const ElementSet> previous);

}  // namespace conjunction::catalog
