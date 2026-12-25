#include "conjunction/reference/due.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <unordered_set>
#include <utility>
#include <vector>

namespace conjunction::reference {
namespace {

struct TableWindow {
  bool present{false};
  UtcTime earliest{};
  UtcTime latest{};
};

enum class Band : int {
  uncovered = 0,
  aged = 1,
  idle = 2,
};

struct DueRank {
  Band band{Band::idle};
  bool missing{false};
  UtcTime request_time{};
  std::size_t index{0};
  CatalogNumber primary{};
};

TableWindow first_window(CatalogNumber primary, std::span<const ReferenceEphemeris> tables) {
  for (const ReferenceEphemeris& table : tables) {
    if (table.primary != primary) continue;
    if (table.samples.empty()) return {};
    TableWindow window;
    window.present = true;
    window.earliest = table.samples[0].time;
    window.latest = table.samples[0].time;
    for (const EphemerisSample& sample : table.samples) {
      if (sample.time.instant < window.earliest.instant) window.earliest = sample.time;
      if (sample.time.instant > window.latest.instant) window.latest = sample.time;
    }
    return window;
  }
  return {};
}

bool contains(const TableWindow& window, UtcTime tca) {
  if (!window.present) return false;
  return tca.instant >= window.earliest.instant && tca.instant <= window.latest.instant;
}

bool before(const DueRank& left, const DueRank& right) {
  if (left.band != right.band) return static_cast<int>(left.band) < static_cast<int>(right.band);
  if (left.missing != right.missing) return left.missing;
  if (!left.missing && left.request_time.instant != right.request_time.instant) {
    return left.request_time.instant < right.request_time.instant;
  }
  return left.index < right.index;
}

}

std::vector<DueRequest> due(
    std::span<const CatalogNumber> primaries,
    std::span<const CloseApproach> close_approaches,
    std::span<const ReferenceEphemeris> tables,
    UtcTime now) {
  std::unordered_set<std::uint32_t> seen;
  seen.reserve(primaries.size());
  std::vector<DueRank> ranks;
  ranks.reserve(primaries.size());

  for (std::size_t index = 0; index < primaries.size(); ++index) {
    const CatalogNumber primary = primaries[index];
    if (!seen.insert(primary.value).second) continue;

    const TableWindow window = first_window(primary, tables);
    bool any_approach = false;
    bool uncovered = false;
    for (const CloseApproach& approach : close_approaches) {
      if (approach.primary != primary) continue;
      any_approach = true;
      if (!contains(window, approach.tca)) uncovered = true;
    }

    const bool missing = !window.present;
    const bool stale = window.present && (now.instant - window.earliest.instant) > std::chrono::hours{12};
    if (!missing && !stale && !uncovered) continue;

    DueRank rank;
    rank.band = uncovered ? Band::uncovered : (any_approach ? Band::aged : Band::idle);
    rank.missing = missing;
    if (!missing) rank.request_time = window.earliest;
    rank.index = index;
    rank.primary = primary;
    ranks.push_back(rank);
  }

  std::sort(ranks.begin(), ranks.end(), before);

  const UtcTime stop{now.instant + std::chrono::days{7}};
  std::vector<DueRequest> requests;
  requests.reserve(ranks.size());
  for (const DueRank& rank : ranks) {
    requests.push_back(DueRequest{rank.primary, now, stop});
  }
  return requests;
}

}  // namespace conjunction::reference
