#pragma once

#include "conjunction/types.hpp"

#include <span>
#include <variant>
#include <vector>

namespace conjunction::screening {

enum class AlertEndCause {
  threshold,
  screening_window,
  no_matching_root,
  primary_removed,
  secondary_absent,
  decay
};

struct Alert {
  CloseApproachId id{};
  CatalogNumber primary{};
  CatalogNumber secondary{};
  UtcTime tca{};
  Kilometers catalog_miss_distance{};
  std::optional<Kilometers> reference_miss_distance{};
  std::optional<ShortTermProbability> short_term_probability{};
  AlertPriority priority{};
  std::chrono::milliseconds primary_element_set_age{};
  std::chrono::milliseconds secondary_element_set_age{};
  ElementSetClass primary_class{ElementSetClass::standard};
  ElementSetClass secondary_class{ElementSetClass::standard};

  [[nodiscard]] Kilometers authoritative_miss_distance() const {
    return reference_miss_distance.value_or(catalog_miss_distance);
  }
};

struct AlertBegan {
  CloseApproachId id{};
  CatalogNumber primary{};
  CatalogNumber secondary{};
  UtcTime tca{};
  Kilometers authoritative_miss_distance{};
  AlertPriority priority{};
};

struct AlertEnded {
  CloseApproachId id{};
  CatalogNumber primary{};
  CatalogNumber secondary{};
  UtcTime tca{};
  Kilometers authoritative_miss_distance{};
  AlertEndCause cause{};
};

struct AlertPriorityChanged {
  CloseApproachId id{};
  CatalogNumber primary{};
  CatalogNumber secondary{};
  UtcTime tca{};
  Kilometers authoritative_miss_distance{};
  AlertPriority from{};
  AlertPriority to{};
};

using AlertTransition = std::variant<AlertBegan, AlertEnded, AlertPriorityChanged>;

// Catalog refresh is not here. The live loop records that outcome itself.
struct RunSummary {
  std::uint64_t admissions{};
  std::uint64_t propagation_omissions{};
  std::uint64_t critical_alerts{};
  std::uint64_t watch_alerts{};
  std::uint64_t reference_covered{};
  std::uint64_t reference_gaps{};
};

// close_approaches replaces the stored set. It includes frozen pairs.
// alert_list is alerts only, in alert priority order.
struct ScreeningResult {
  std::vector<CloseApproach> close_approaches{};
  std::vector<Alert> alert_list{};
  std::vector<AlertTransition> transitions{};
  RunSummary summary{};
};

// Pure. Does not fetch, and does not read the assessment store.
// catalog is the set the live loop kept after catalog::refresh.
// previous is the complete stored set, including close approaches that are not alerts.
// run_start is the UTC instant the screening window opens. The window is seven days.
[[nodiscard]] ScreeningResult screen(
    const OperatorConfiguration& configuration,
    std::span<const ElementSet> catalog,
    std::span<const ReferenceEphemeris> reference_ephemerides,
    std::span<const CloseApproach> previous,
    UtcTime run_start);

}  // namespace conjunction::screening
