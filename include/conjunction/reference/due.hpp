#pragma once

#include "conjunction/types.hpp"

#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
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

// Horizons format=text VECTORS. nullopt if the body is not a usable table.
[[nodiscard]] std::optional<ReferenceEphemeris> parse_vectors(
    CatalogNumber primary, std::string_view body);

// nullopt if path is missing, a directory, unreadable, or not a usable table.
[[nodiscard]] std::optional<ReferenceEphemeris> load_vectors_file(
    CatalogNumber primary, const std::filesystem::path& path);

// Lookup, then VECTORS. nullopt on HTTP failure or a lookup that is not one spacecraft.
[[nodiscard]] std::optional<ReferenceEphemeris> fetch_horizons(const DueRequest& request);

}  // namespace conjunction::reference
