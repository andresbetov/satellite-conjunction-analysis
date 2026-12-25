#include "conjunction/reference/due.hpp"

namespace conjunction::reference {

std::vector<DueRequest> due(
    [[maybe_unused]] std::span<const CatalogNumber> primaries,
    [[maybe_unused]] std::span<const CloseApproach> close_approaches,
    [[maybe_unused]] std::span<const ReferenceEphemeris> tables,
    [[maybe_unused]] UtcTime now) {
  return {};
}

}  // namespace conjunction::reference
