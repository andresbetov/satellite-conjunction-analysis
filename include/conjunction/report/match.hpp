#pragma once

#include "conjunction/types.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace conjunction::report {

// The two catalog numbers are an unordered pair. Column order is not primary then secondary.
struct PublicMinimum {
  CatalogNumber object_a{};
  CatalogNumber object_b{};
  UtcTime published_tca{};
  Kilometers published_minimum_range{};
};

// Compared quantity is published minimum range against catalog miss distance.
struct PublicMatch {
  std::size_t public_index{};
  CloseApproachId close_approach{};
  Kilometers catalog_miss_distance{};
  Kilometers published_minimum_range{};
  Kilometers catalog_minus_published{};
};

// Does not propagate and does not read the assessment store.
[[nodiscard]] std::vector<PublicMatch> match(
    std::span<const CloseApproach> close_approaches,
    std::span<const PublicMinimum> public_rows);

}  // namespace conjunction::report
