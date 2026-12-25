#pragma once

#include <chrono>
#include <compare>
#include <cstdint>
#include <optional>
#include <vector>

namespace conjunction {

struct CatalogNumber {
  std::uint32_t value{};

  friend constexpr bool operator==(CatalogNumber, CatalogNumber) = default;
  friend constexpr auto operator<=>(CatalogNumber, CatalogNumber) = default;
};

struct Kilometers {
  double value{};
};

struct Meters {
  double value{};
};

// UTC. Callers convert TDB and TT before these values are built.
struct UtcTime {
  std::chrono::sys_time<std::chrono::milliseconds> instant{};
};

// Geocentric GCRF. Position is kilometers. Velocity is kilometers per second.
struct Vec3 {
  double x{};
  double y{};
  double z{};
};

enum class ElementSetClass { standard, supplemental };

enum class Propagator { sgp4, sdp4 };

struct ElementSet {
  CatalogNumber catalog_number{};
  UtcTime epoch{};
  ElementSetClass element_set_class{ElementSetClass::standard};
  Propagator propagator{Propagator::sgp4};
  std::optional<UtcTime> decay_epoch{};
  double mean_motion_rev_per_day{};
  double eccentricity{};
  double inclination_rad{};
  double raan_rad{};
  double arg_of_perigee_rad{};
  double mean_anomaly_rad{};
  double bstar{};
  double mean_motion_dot{};
  double mean_motion_ddot{};
};

struct EphemerisSample {
  UtcTime time{};
  Vec3 position_km{};
  Vec3 velocity_km_s{};
};

// Samples are UTC-sorted. A secondary has none.
struct ReferenceEphemeris {
  CatalogNumber primary{};
  std::vector<EphemerisSample> samples{};
};

// 1-σ kilometers, diagonal in the object's radial / in-track / cross-track frame.
struct RicDiagonal {
  Kilometers radial{};
  Kilometers in_track{};
  Kilometers cross_track{};
};

struct HardBodyOverride {
  CatalogNumber catalog_number{};
  Meters radius{};
};

// Replaces that object's assumed diagonal before the same sum. Absent means the
// built-in assumed covariance.
struct CovarianceOverride {
  CatalogNumber catalog_number{};
  RicDiagonal one_sigma{};
};

struct OperatorConfiguration {
  std::vector<CatalogNumber> primaries{};
  Kilometers threshold{};
  std::vector<HardBodyOverride> hard_body_overrides{};
  std::vector<CovarianceOverride> covariance_overrides{};
};

// Secondary minus primary, in GCRF, at TCA.
struct RelativeState {
  Vec3 position_km{};
  Vec3 velocity_km_s{};
};

// Position only, kilometers squared, encounter frame.
struct CombinedCovariance {
  double km2[3][3]{};
};

// Both present together, and only on a short-term encounter.
struct ShortTermProbability {
  double assumed{};
  double maximum{};
};

enum class AlertPriority { critical, watch };

struct CloseApproachId {
  std::uint64_t value{};

  friend constexpr bool operator==(CloseApproachId, CloseApproachId) = default;
};

struct CloseApproach {
  CloseApproachId id{};
  CatalogNumber primary{};
  CatalogNumber secondary{};
  UtcTime tca{};
  Kilometers catalog_miss_distance{};
  std::optional<Kilometers> reference_miss_distance{};
  RelativeState relative_state{};
  CombinedCovariance combined_covariance{};
  std::chrono::milliseconds primary_element_set_age{};
  std::chrono::milliseconds secondary_element_set_age{};
  ElementSetClass primary_class{ElementSetClass::standard};
  ElementSetClass secondary_class{ElementSetClass::standard};
  std::optional<ShortTermProbability> short_term_probability{};
  std::optional<AlertPriority> alert{};

  [[nodiscard]] Kilometers authoritative_miss_distance() const {
    return reference_miss_distance.value_or(catalog_miss_distance);
  }
};

}  // namespace conjunction
