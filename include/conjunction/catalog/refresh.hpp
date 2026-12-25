#pragma once

#include "conjunction/types.hpp"

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace conjunction::catalog {

enum class RefreshOutcome { applied, rejected };

// element_sets is the catalog to keep. On rejected, that is the previous catalog.
struct RefreshResult {
  std::vector<ElementSet> element_sets{};
  RefreshOutcome outcome{RefreshOutcome::rejected};
};

// Fetches CelesTrak GP groups.
// A rejected refresh keeps the previous element sets.
[[nodiscard]] RefreshResult refresh(std::span<const ElementSet> previous);

// One group body in fetch order. element_set_class selects the merge rule.
struct GroupBody {
  ElementSetClass element_set_class{ElementSetClass::standard};
  std::string json{};
};

// Parses, merges, and accepts or rejects. nullopt is a failed fetch and copies previous.
// A body that is not a JSON array of records is a failed fetch.
[[nodiscard]] RefreshResult merge_groups(
    std::span<const ElementSet> previous,
    const std::optional<std::vector<GroupBody>>& groups);

// Reads root/standard/*.json then root/supplemental/*.json, lexicographic by file name.
// Missing root, a missing class directory, an unreadable file, or a file that is not a
// JSON array of records is nullopt. An empty class directory publishes no groups.
[[nodiscard]] std::optional<std::vector<GroupBody>> load_group_directory(
    const std::filesystem::path& root);

// First occurrence of key= inside href values, in document order. key is "GROUP" or "FILE".
[[nodiscard]] std::vector<std::string> query_values_in_hrefs(std::string_view html, std::string_view key);

}  // namespace conjunction::catalog
