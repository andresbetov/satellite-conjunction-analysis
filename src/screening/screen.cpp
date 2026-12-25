#include "conjunction/screening/screen.hpp"

namespace conjunction::screening {

ScreeningResult screen(
    [[maybe_unused]] const OperatorConfiguration& configuration,
    [[maybe_unused]] std::span<const ElementSet> catalog,
    [[maybe_unused]] std::span<const ReferenceEphemeris> reference_ephemerides,
    [[maybe_unused]] std::span<const CloseApproach> previous,
    [[maybe_unused]] UtcTime run_start) {
  return {};
}

}  // namespace conjunction::screening
