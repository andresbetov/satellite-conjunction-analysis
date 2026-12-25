#include "conjunction/screening/screen.hpp"

#include "propagate.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace conjunction::screening {
namespace {

constexpr double k_gate_floor_km = 50.0;
constexpr double k_gate_slop_km = 1e-9;
constexpr double k_flat_speed_km_s = 1e-9;
constexpr double k_flat_rate = 1e-8;
constexpr double k_short_term_seconds = 60.0;
constexpr double k_critical_miss_km = 1.0;
constexpr double k_critical_probability = 1e-4;
constexpr double k_eigen_floor_km2 = 1e-18;
constexpr double k_min_allowance_s = 20.0 * 60.0;
constexpr double k_max_allowance_s = 6.0 * 60.0 * 60.0;

double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

double norm(Vec3 v) { return std::sqrt(dot(v, v)); }

Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

Vec3 scale(Vec3 v, double s) { return {v.x * s, v.y * s, v.z * s}; }

Vec3 cross(Vec3 a, Vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

bool in_window(UtcTime tca, UtcTime run_start) {
  const auto end = run_start.instant + std::chrono::days{7};
  return tca.instant >= run_start.instant && tca.instant <= end;
}

bool decayed_by(const ElementSet* element, UtcTime tca) {
  return element != nullptr && element->decay_epoch && element->decay_epoch->instant <= tca.instant;
}

double allowance_seconds(const ElementSet& element) {
  if (!(element.mean_motion_rev_per_day > 0.0)) {
    return k_max_allowance_s;
  }
  const double quarter = 0.25 * 86400.0 / element.mean_motion_rev_per_day;
  return std::clamp(quarter, k_min_allowance_s, k_max_allowance_s);
}

bool near_sample(UtcTime a, UtcTime b) {
  return std::chrono::abs(a.instant - b.instant) <= std::chrono::microseconds{500};
}

EphemerisSample hermite(const EphemerisSample& left, const EphemerisSample& right, UtcTime tca) {
  const double step = std::chrono::duration<double>(right.time.instant - left.time.instant).count();
  EphemerisSample out;
  out.time = tca;
  if (!(step > 0.0)) {
    out.position_km = left.position_km;
    out.velocity_km_s = left.velocity_km_s;
    return out;
  }
  const double u = std::chrono::duration<double>(tca.instant - left.time.instant).count() / step;
  const double u2 = u * u;
  const double u3 = u2 * u;
  const double h00 = 2.0 * u3 - 3.0 * u2 + 1.0;
  const double h10 = u3 - 2.0 * u2 + u;
  const double h01 = -2.0 * u3 + 3.0 * u2;
  const double h11 = u3 - u2;
  const double d00 = 6.0 * u2 - 6.0 * u;
  const double d10 = 3.0 * u2 - 4.0 * u + 1.0;
  const double d01 = -6.0 * u2 + 6.0 * u;
  const double d11 = 3.0 * u2 - 2.0 * u;
  auto position = [&](double p0, double v0, double p1, double v1) {
    return h00 * p0 + h10 * step * v0 + h01 * p1 + h11 * step * v1;
  };
  auto velocity = [&](double p0, double v0, double p1, double v1) {
    return (d00 * p0 + d10 * step * v0 + d01 * p1 + d11 * step * v1) / step;
  };
  const Vec3 p0 = left.position_km;
  const Vec3 v0 = left.velocity_km_s;
  const Vec3 p1 = right.position_km;
  const Vec3 v1 = right.velocity_km_s;
  out.position_km = {position(p0.x, v0.x, p1.x, v1.x), position(p0.y, v0.y, p1.y, v1.y),
                     position(p0.z, v0.z, p1.z, v1.z)};
  out.velocity_km_s = {velocity(p0.x, v0.x, p1.x, v1.x), velocity(p0.y, v0.y, p1.y, v1.y),
                       velocity(p0.z, v0.z, p1.z, v1.z)};
  return out;
}

std::optional<EphemerisSample> sample_at(const ReferenceEphemeris& table, UtcTime tca) {
  if (table.samples.empty()) {
    return std::nullopt;
  }
  std::vector<EphemerisSample> samples = table.samples;
  std::stable_sort(samples.begin(), samples.end(), [](const EphemerisSample& a, const EphemerisSample& b) {
    return a.time.instant < b.time.instant;
  });
  if (samples.size() == 1) {
    if (!near_sample(samples.front().time, tca)) {
      return std::nullopt;
    }
    EphemerisSample sample = samples.front();
    sample.time = tca;
    return sample;
  }
  if (tca.instant < samples.front().time.instant || tca.instant > samples.back().time.instant) {
    return std::nullopt;
  }
  for (const EphemerisSample& sample : samples) {
    if (near_sample(sample.time, tca)) {
      EphemerisSample copy = sample;
      copy.time = tca;
      return copy;
    }
  }
  const auto right = std::upper_bound(
      samples.begin(), samples.end(), tca,
      [](UtcTime time, const EphemerisSample& sample) { return time.instant < sample.time.instant; });
  if (right == samples.begin() || right == samples.end()) {
    return std::nullopt;
  }
  return hermite(*std::prev(right), *right, tca);
}

std::optional<EphemerisSample> reference_at(std::span<const ReferenceEphemeris> tables,
                                            CatalogNumber primary, UtcTime tca) {
  for (const ReferenceEphemeris& table : tables) {
    if (table.primary != primary) {
      continue;
    }
    return sample_at(table, tca);
  }
  return std::nullopt;
}

struct Basis {
  Vec3 radial{};
  Vec3 in_track{};
  Vec3 cross_track{};
};

Basis ric_basis(Vec3 position, Vec3 velocity) {
  const double radius = norm(position);
  const Vec3 radial = radius < 1e-9 ? Vec3{1.0, 0.0, 0.0} : scale(position, 1.0 / radius);
  const Vec3 angular = cross(position, velocity);
  const double angular_norm = norm(angular);
  Vec3 cross_track;
  if (angular_norm < 1e-12) {
    const Vec3 aux = std::abs(radial.x) < 0.9 ? Vec3{1.0, 0.0, 0.0} : Vec3{0.0, 1.0, 0.0};
    const Vec3 sided = cross(radial, aux);
    cross_track = scale(sided, 1.0 / norm(sided));
  } else {
    cross_track = scale(angular, 1.0 / angular_norm);
  }
  return {radial, cross(cross_track, radial), cross_track};
}

void add_axis(double covariance[3][3], Vec3 axis, double variance) {
  const double c[3] = {axis.x, axis.y, axis.z};
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 3; ++col) {
      covariance[row][col] += variance * c[row] * c[col];
    }
  }
}

struct Sigmas {
  double radial{};
  double in_track{};
  double cross_track{};
  bool zero_override{};
};

Sigmas sigmas_for(CatalogNumber id, bool reference, double age_days,
                  const OperatorConfiguration& configuration) {
  for (const CovarianceOverride& over : configuration.covariance_overrides) {
    if (over.catalog_number != id) {
      continue;
    }
    Sigmas sigmas{over.one_sigma.radial.value, over.one_sigma.in_track.value,
                  over.one_sigma.cross_track.value, false};
    sigmas.zero_override = sigmas.radial == 0.0 || sigmas.in_track == 0.0 || sigmas.cross_track == 0.0;
    return sigmas;
  }
  if (reference) {
    return {0.1, 0.3, 0.1, false};
  }
  return {0.5, 1.0 + 2.0 * age_days, 0.5, false};
}

double hard_body_m(CatalogNumber id, const OperatorConfiguration& configuration) {
  for (const HardBodyOverride& over : configuration.hard_body_overrides) {
    if (over.catalog_number == id) {
      return over.radius.value;
    }
  }
  return 10.0;
}

double bilinear(const double covariance[3][3], Vec3 left, Vec3 right) {
  const double c[3] = {right.x, right.y, right.z};
  double product[3] = {};
  for (int row = 0; row < 3; ++row) {
    product[row] = covariance[row][0] * c[0] + covariance[row][1] * c[1] + covariance[row][2] * c[2];
  }
  return left.x * product[0] + left.y * product[1] + left.z * product[2];
}

struct Principal {
  double first{};
  double second{};
  double miss_x{};
  double miss_y{};
};

Principal principal_frame(double a, double b, double c, double miss_x, double miss_y) {
  Principal out;
  double x1 = 1.0;
  double y1 = 0.0;
  double x2 = 0.0;
  double y2 = 1.0;
  if (std::abs(b) <= 1e-18 * (std::abs(a) + std::abs(c) + 1.0)) {
    out.first = a;
    out.second = c;
  } else {
    const double difference = a - c;
    const double discriminant = std::sqrt(difference * difference + 4.0 * b * b);
    out.first = 0.5 * (a + c + discriminant);
    out.second = 0.5 * (a + c - discriminant);
    x1 = b;
    y1 = out.first - a;
    const double length = std::hypot(x1, y1);
    if (length == 0.0) {
      x1 = 1.0;
      y1 = 0.0;
    } else {
      x1 /= length;
      y1 /= length;
    }
    x2 = -y1;
    y2 = x1;
  }
  out.miss_x = x1 * miss_x + y1 * miss_y;
  out.miss_y = x2 * miss_x + y2 * miss_y;
  return out;
}

int chan_terms(double u, double v) {
  if (u <= 0.01 || v <= 1.0) {
    return 3;
  }
  if (u <= 1.0 || v <= 9.0) {
    return 10;
  }
  if (u <= 25.0 || v <= 25.0) {
    return 20;
  }
  return 60;
}

double chan_probability(double u, double v, int terms) {
  if (!(u >= 0.0) || !(v >= 0.0) || terms < 1) {
    return 0.0;
  }
  const double half_u = 0.5 * u;
  const double half_v = 0.5 * v;
  const double exp_u = std::exp(-half_u);
  double term_v = std::exp(-half_v);
  double term_u = 1.0;
  double sum_u = 1.0;
  double probability = 0.0;
  for (int index = 0; index < terms; ++index) {
    const double inner = exp_u == 0.0 ? 0.0 : std::min(1.0, exp_u * sum_u);
    probability += term_v * (1.0 - inner);
    const double next = static_cast<double>(index + 1);
    term_v *= half_v / next;
    term_u *= half_u / next;
    sum_u += term_u;
  }
  if (!std::isfinite(probability) || probability < 0.0) {
    return 0.0;
  }
  return std::min(1.0, probability);
}

double probability_from_plane(const Principal& plane, double radius_km, bool zero_override) {
  if ((plane.first <= 0.0 || plane.second <= 0.0) && zero_override) {
    return std::hypot(plane.miss_x, plane.miss_y) <= radius_km ? 1.0 : 0.0;
  }
  const double sx = std::sqrt(std::max(plane.first, k_eigen_floor_km2));
  const double sy = std::sqrt(std::max(plane.second, k_eigen_floor_km2));
  const double u = (radius_km * radius_km) / (sx * sy);
  const double vx = plane.miss_x / sx;
  const double vy = plane.miss_y / sy;
  const double v = vx * vx + vy * vy;
  return chan_probability(u, v, chan_terms(u, v));
}

bool encounter_axes(Vec3 relative_position, Vec3 relative_velocity, Vec3& along, Vec3& across, Vec3& velocity) {
  const double speed = norm(relative_velocity);
  if (!(speed > k_flat_speed_km_s)) {
    return false;
  }
  velocity = scale(relative_velocity, 1.0 / speed);
  const Vec3 in_plane = sub(relative_position, scale(velocity, dot(relative_position, velocity)));
  const double in_norm = norm(in_plane);
  if (in_norm < 1e-12) {
    const Vec3 aux = std::abs(velocity.x) < 0.9 ? Vec3{1.0, 0.0, 0.0} : Vec3{0.0, 1.0, 0.0};
    const Vec3 sided = cross(aux, velocity);
    along = scale(sided, 1.0 / norm(sided));
  } else {
    along = scale(in_plane, 1.0 / in_norm);
  }
  across = cross(velocity, along);
  return true;
}

double maximum_probability(const Principal& shape, double radius_km) {
  auto at = [&](double log_scale) {
    const double scale = std::exp(log_scale);
    Principal scaled = shape;
    scaled.first *= scale * scale;
    scaled.second *= scale * scale;
    return probability_from_plane(scaled, radius_km, false);
  };
  double best_log = 0.0;
  double best = at(0.0);
  for (int step = -60; step <= 60; ++step) {
    const double log_scale = 0.25 * step;
    const double value = at(log_scale);
    if (value > best) {
      best = value;
      best_log = log_scale;
    }
  }
  double low = best_log - 0.5;
  double high = best_log + 0.5;
  constexpr double k_phi = 0.6180339887498949;
  double left = high - k_phi * (high - low);
  double right = low + k_phi * (high - low);
  double left_value = at(left);
  double right_value = at(right);
  for (int iteration = 0; iteration < 40; ++iteration) {
    if (left_value < right_value) {
      low = left;
      left = right;
      left_value = right_value;
      right = low + k_phi * (high - low);
      right_value = at(right);
    } else {
      high = right;
      right = left;
      right_value = left_value;
      left = high - k_phi * (high - low);
      left_value = at(left);
    }
  }
  best = std::max(best, std::max(left_value, right_value));
  if (!std::isfinite(best) || best < 0.0) {
    return 0.0;
  }
  return std::min(1.0, best);
}

struct Root {
  UtcTime tca{};
  double catalog_miss_km{};
  Vec3 primary_position{};
  Vec3 primary_velocity{};
  Vec3 secondary_position{};
  Vec3 secondary_velocity{};
};

bool flat_rate(double range_rate, double range, double speed) {
  if (speed < k_flat_speed_km_s) {
    return true;
  }
  return std::abs(range_rate) <= k_flat_rate * range * speed;
}

UtcTime time_from_unix(double unix_seconds) {
  const auto rounded = std::chrono::round<std::chrono::milliseconds>(std::chrono::duration<double>(unix_seconds));
  return UtcTime{std::chrono::sys_time<std::chrono::milliseconds>{rounded}};
}

bool state_at(Trajectory& trajectory, double unix_seconds, Vec3& position, Vec3& velocity) {
  if (!gcrf_at(trajectory, unix_seconds, position, velocity)) {
    trajectory.failed = true;
    return false;
  }
  return true;
}

std::vector<Root> find_roots(Trajectory& primary, Trajectory& secondary, double gate_km) {
  struct Sample {
    double unix{};
    UtcTime time{};
    double range_rate{};
    double range{};
    double speed{};
    Vec3 primary_position{};
    Vec3 primary_velocity{};
    Vec3 secondary_position{};
    Vec3 secondary_velocity{};
  };
  std::vector<Sample> samples;
  std::size_t left = 0;
  std::size_t right = 0;
  while (left < primary.samples.size() && right < secondary.samples.size()) {
    const auto primary_time = primary.samples[left].time.instant;
    const auto secondary_time = secondary.samples[right].time.instant;
    if (primary_time < secondary_time) {
      ++left;
      continue;
    }
    if (secondary_time < primary_time) {
      ++right;
      continue;
    }
    const EphemerisSample& first = primary.samples[left];
    const EphemerisSample& second = secondary.samples[right];
    Sample sample;
    sample.time = first.time;
    sample.unix = unix_seconds_of(sample.time);
    sample.primary_position = first.position_km;
    sample.primary_velocity = first.velocity_km_s;
    sample.secondary_position = second.position_km;
    sample.secondary_velocity = second.velocity_km_s;
    const Vec3 relative_position = sub(sample.secondary_position, sample.primary_position);
    const Vec3 relative_velocity = sub(sample.secondary_velocity, sample.primary_velocity);
    sample.range = norm(relative_position);
    sample.speed = norm(relative_velocity);
    sample.range_rate = dot(relative_position, relative_velocity);
    samples.push_back(sample);
    ++left;
    ++right;
  }

  auto blocked = [&](double unix_seconds) {
    const auto expired = [&](const Trajectory& trajectory) {
      return trajectory.elements != nullptr && trajectory.elements->decay_epoch &&
             unix_seconds >= unix_seconds_of(*trajectory.elements->decay_epoch);
    };
    return expired(primary) || expired(secondary);
  };

  std::vector<Root> roots;
  bool found_minimum = false;
  for (std::size_t index = 0; index + 1 < samples.size(); ++index) {
    const Sample& start = samples[index];
    const Sample& finish = samples[index + 1];
    const bool start_flat = flat_rate(start.range_rate, start.range, start.speed);
    const bool finish_flat = flat_rate(finish.range_rate, finish.range, finish.speed);
    if (!(start.range_rate <= 0.0 && finish.range_rate >= 0.0) || (start_flat && finish_flat)) {
      continue;
    }
    found_minimum = true;
    double low = start.unix;
    double high = finish.unix;
    double low_rate = start.range_rate;
    for (int iteration = 0; iteration < 60 && high - low >= 5e-4; ++iteration) {
      const double mid = 0.5 * (low + high);
      Vec3 primary_position;
      Vec3 primary_velocity;
      Vec3 secondary_position;
      Vec3 secondary_velocity;
      if (!state_at(primary, mid, primary_position, primary_velocity) ||
          !state_at(secondary, mid, secondary_position, secondary_velocity)) {
        return {};
      }
      const double mid_rate = dot(sub(secondary_position, primary_position), sub(secondary_velocity, primary_velocity));
      if (mid_rate < 0.0) {
        low = mid;
        low_rate = mid_rate;
      } else {
        high = mid;
      }
    }
    if (low_rate == 0.0) {
      high = low;
    }
    double refined = 0.5 * (low + high);
    const double snapped = std::clamp(unix_seconds_of(time_from_unix(refined)), start.unix, finish.unix);
    if (blocked(snapped)) {
      continue;
    }
    Root root;
    root.tca = time_from_unix(snapped);
    if (!state_at(primary, unix_seconds_of(root.tca), root.primary_position, root.primary_velocity) ||
        !state_at(secondary, unix_seconds_of(root.tca), root.secondary_position, root.secondary_velocity)) {
      return {};
    }
    root.catalog_miss_km = norm(sub(root.secondary_position, root.primary_position));
    if (root.catalog_miss_km <= gate_km + k_gate_slop_km) {
      roots.push_back(root);
    }
  }

  std::sort(roots.begin(), roots.end(), [](const Root& a, const Root& b) { return a.tca.instant < b.tca.instant; });
  std::vector<Root> unique;
  for (const Root& root : roots) {
    if (!unique.empty() && std::chrono::abs(root.tca.instant - unique.back().tca.instant) < std::chrono::seconds{1}) {
      if (root.catalog_miss_km < unique.back().catalog_miss_km) {
        unique.back() = root;
      }
      continue;
    }
    unique.push_back(root);
  }

  if (!found_minimum && !samples.empty()) {
    bool flat = true;
    double minimum = samples.front().range;
    std::size_t earliest = 0;
    for (std::size_t index = 0; index < samples.size(); ++index) {
      if (!flat_rate(samples[index].range_rate, samples[index].range, samples[index].speed)) {
        flat = false;
      }
      if (samples[index].range < minimum - k_gate_slop_km) {
        minimum = samples[index].range;
        earliest = index;
      }
    }
    if (flat && minimum <= gate_km + k_gate_slop_km && !blocked(samples[earliest].unix)) {
      Root root;
      root.tca = samples[earliest].time;
      root.catalog_miss_km = samples[earliest].range;
      root.primary_position = samples[earliest].primary_position;
      root.primary_velocity = samples[earliest].primary_velocity;
      root.secondary_position = samples[earliest].secondary_position;
      root.secondary_velocity = samples[earliest].secondary_velocity;
      unique.push_back(root);
    }
  }
  return unique;
}

struct Draft {
  CloseApproach approach{};
  bool needs_id{false};
};

Draft make_draft(const Root& root, const ElementSet& primary, const ElementSet& secondary,
                 std::span<const ReferenceEphemeris> references, const OperatorConfiguration& configuration,
                 UtcTime run_start) {
  Draft draft;
  CloseApproach& approach = draft.approach;
  approach.primary = primary.catalog_number;
  approach.secondary = secondary.catalog_number;
  approach.tca = root.tca;
  const Vec3 catalog_position = sub(root.secondary_position, root.primary_position);
  approach.catalog_miss_distance = Kilometers{norm(catalog_position)};
  approach.primary_class = primary.element_set_class;
  approach.secondary_class = secondary.element_set_class;
  approach.primary_element_set_age = root.tca.instant - primary.epoch.instant;
  approach.secondary_element_set_age = root.tca.instant - secondary.epoch.instant;

  Vec3 primary_position = root.primary_position;
  Vec3 primary_velocity = root.primary_velocity;
  bool covered = false;
  if (const std::optional<EphemerisSample> reference =
          reference_at(references, primary.catalog_number, root.tca)) {
    primary_position = reference->position_km;
    primary_velocity = reference->velocity_km_s;
    covered = true;
  }
  const Vec3 relative_position = sub(root.secondary_position, primary_position);
  const Vec3 relative_velocity = sub(root.secondary_velocity, primary_velocity);
  approach.relative_state = {relative_position, relative_velocity};
  if (covered) {
    approach.reference_miss_distance = Kilometers{norm(relative_position)};
  }

  const auto age_days = [](std::chrono::milliseconds age) {
    return std::max(0.0, std::chrono::duration<double>(age).count() / 86400.0);
  };
  const Sigmas primary_sigma =
      sigmas_for(primary.catalog_number, covered, age_days(approach.primary_element_set_age), configuration);
  const Sigmas secondary_sigma =
      sigmas_for(secondary.catalog_number, false, age_days(approach.secondary_element_set_age), configuration);
  const Basis primary_basis = ric_basis(primary_position, primary_velocity);
  const Basis secondary_basis = ric_basis(root.secondary_position, root.secondary_velocity);
  double covariance[3][3] = {};
  auto accumulate = [&](const Basis& basis, const Sigmas& sigma) {
    add_axis(covariance, basis.radial, sigma.radial * sigma.radial);
    add_axis(covariance, basis.in_track, sigma.in_track * sigma.in_track);
    add_axis(covariance, basis.cross_track, sigma.cross_track * sigma.cross_track);
  };
  accumulate(primary_basis, primary_sigma);
  accumulate(secondary_basis, secondary_sigma);
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 3; ++col) {
      approach.combined_covariance.km2[row][col] = covariance[row][col];
    }
  }

  const double radius_km =
      (hard_body_m(primary.catalog_number, configuration) + hard_body_m(secondary.catalog_number, configuration)) /
      1000.0;
  Vec3 along;
  Vec3 across;
  Vec3 velocity_hat;
  const double speed = norm(relative_velocity);
  if (encounter_axes(relative_position, relative_velocity, along, across, velocity_hat)) {
    const double along_track_variance = bilinear(covariance, velocity_hat, velocity_hat);
    const double dwell = std::sqrt(std::max(0.0, along_track_variance)) / speed;
    if (dwell <= k_short_term_seconds && speed > k_flat_speed_km_s) {
      const Principal combined =
          principal_frame(bilinear(covariance, along, along), bilinear(covariance, along, across),
                          bilinear(covariance, across, across), dot(relative_position, along),
                          dot(relative_position, across));
      double shape[3][3] = {};
      add_axis(shape, primary_basis.radial, 1.0);
      add_axis(shape, primary_basis.in_track, 9.0);
      add_axis(shape, primary_basis.cross_track, 1.0);
      const Principal scaled = principal_frame(bilinear(shape, along, along), bilinear(shape, along, across),
                                               bilinear(shape, across, across), dot(relative_position, along),
                                               dot(relative_position, across));
      ShortTermProbability probability;
      probability.assumed =
          probability_from_plane(combined, radius_km, primary_sigma.zero_override || secondary_sigma.zero_override);
      probability.maximum = maximum_probability(scaled, radius_km);
      approach.short_term_probability = probability;
    }
  }

  const double authoritative = approach.authoritative_miss_distance().value;
  if (authoritative <= configuration.threshold.value && in_window(approach.tca, run_start)) {
    const bool critical_probability =
        approach.short_term_probability && approach.short_term_probability->assumed >= k_critical_probability;
    approach.alert = authoritative <= k_critical_miss_km || critical_probability ? AlertPriority::critical
                                                                                 : AlertPriority::watch;
  }
  return draft;
}

AlertEndCause unmatched_cause(const CloseApproach& stored, const ElementSet* primary, const ElementSet* secondary,
                              UtcTime run_start) {
  if (decayed_by(primary, stored.tca) || decayed_by(secondary, stored.tca)) {
    return AlertEndCause::decay;
  }
  if (!in_window(stored.tca, run_start)) {
    return AlertEndCause::screening_window;
  }
  return AlertEndCause::no_matching_root;
}

struct Removal {
  const CloseApproach* approach{};
  AlertEndCause cause{};
};

struct Work {
  Trajectory* primary{};
  Trajectory* secondary{};
  std::vector<const CloseApproach*> stored;
  std::vector<Draft> drafts;
  std::vector<Removal> removals;
};

struct OutItem {
  CloseApproach approach{};
  bool needs_id{false};
  bool admission{false};
};

std::uint64_t transition_id(const AlertTransition& transition) {
  return std::visit([](const auto& item) { return item.id.value; }, transition);
}

Alert to_alert(const CloseApproach& approach) {
  Alert alert;
  alert.id = approach.id;
  alert.primary = approach.primary;
  alert.secondary = approach.secondary;
  alert.tca = approach.tca;
  alert.catalog_miss_distance = approach.catalog_miss_distance;
  alert.reference_miss_distance = approach.reference_miss_distance;
  alert.short_term_probability = approach.short_term_probability;
  alert.priority = *approach.alert;
  alert.primary_element_set_age = approach.primary_element_set_age;
  alert.secondary_element_set_age = approach.secondary_element_set_age;
  alert.primary_class = approach.primary_class;
  alert.secondary_class = approach.secondary_class;
  return alert;
}

bool alert_before(const Alert& left, const Alert& right) {
  if (left.priority != right.priority) {
    return left.priority == AlertPriority::critical;
  }
  const double left_miss = left.authoritative_miss_distance().value;
  const double right_miss = right.authoritative_miss_distance().value;
  if (left_miss != right_miss) {
    return left_miss < right_miss;
  }
  const bool left_probability = left.short_term_probability.has_value();
  const bool right_probability = right.short_term_probability.has_value();
  if (left_probability != right_probability) {
    return left_probability;
  }
  if (left_probability && right_probability &&
      left.short_term_probability->assumed != right.short_term_probability->assumed) {
    return left.short_term_probability->assumed > right.short_term_probability->assumed;
  }
  if (left.tca.instant != right.tca.instant) {
    return left.tca.instant < right.tca.instant;
  }
  if (left.primary != right.primary) {
    return left.primary < right.primary;
  }
  if (left.secondary != right.secondary) {
    return left.secondary < right.secondary;
  }
  return left.id.value < right.id.value;
}

}

ScreeningResult screen(const OperatorConfiguration& configuration, std::span<const ElementSet> catalog,
                       std::span<const ReferenceEphemeris> reference_ephemerides,
                       std::span<const CloseApproach> previous, UtcTime run_start) {
  std::vector<const ElementSet*> ordered;
  std::unordered_map<std::uint32_t, std::size_t> index_of;
  ordered.reserve(catalog.size());
  for (const ElementSet& element : catalog) {
    if (index_of.contains(element.catalog_number.value)) {
      continue;
    }
    index_of.emplace(element.catalog_number.value, ordered.size());
    ordered.push_back(&element);
  }

  std::vector<Trajectory> paths;
  paths.reserve(ordered.size());
  for (const ElementSet* element : ordered) {
    paths.push_back(propagate_trajectory(*element, run_start));
  }

  std::vector<CatalogNumber> primaries;
  std::unordered_set<std::uint32_t> primary_ids;
  primaries.reserve(configuration.primaries.size());
  for (CatalogNumber primary : configuration.primaries) {
    if (primary_ids.insert(primary.value).second) {
      primaries.push_back(primary);
    }
  }

  std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<const CloseApproach*>> stored;
  std::vector<Removal> ended;
  for (const CloseApproach& approach : previous) {
    if (!primary_ids.contains(approach.primary.value)) {
      ended.push_back({&approach, AlertEndCause::primary_removed});
      continue;
    }
    if (!index_of.contains(approach.secondary.value)) {
      ended.push_back({&approach, AlertEndCause::secondary_absent});
      continue;
    }
    stored[{approach.primary.value, approach.secondary.value}].push_back(&approach);
  }

  Trajectory missing;
  missing.failed = true;
  const double gate_km = std::max(k_gate_floor_km, configuration.threshold.value);
  std::vector<Work> works;
  for (CatalogNumber primary_number : primaries) {
    const auto primary_index = index_of.find(primary_number.value);
    Trajectory* primary_path = primary_index == index_of.end() ? &missing : &paths[primary_index->second];
    for (std::size_t secondary_index = 0; secondary_index < ordered.size(); ++secondary_index) {
      if (ordered[secondary_index]->catalog_number == primary_number) {
        continue;
      }
      Work work;
      work.primary = primary_path;
      work.secondary = &paths[secondary_index];
      const auto found = stored.find({primary_number.value, ordered[secondary_index]->catalog_number.value});
      if (found != stored.end()) {
        work.stored = found->second;
      }
      if (!work.primary->failed && !work.secondary->failed && work.primary->elements != nullptr &&
          work.secondary->elements != nullptr) {
        std::vector<Root> roots = find_roots(*work.primary, *work.secondary, gate_km);
        if (!work.primary->failed && !work.secondary->failed) {
          const double allowance = allowance_seconds(*work.primary->elements);
          std::vector<int> root_of_stored(work.stored.size(), -1);
          std::vector<int> stored_of_root(roots.size(), -1);
          struct Candidate {
            double gap{};
            std::int64_t root_ms{};
            std::int64_t stored_ms{};
            std::size_t root{};
            std::size_t stored{};
          };
          std::vector<Candidate> candidates;
          for (std::size_t root_index = 0; root_index < roots.size(); ++root_index) {
            for (std::size_t stored_index = 0; stored_index < work.stored.size(); ++stored_index) {
              const auto gap = std::chrono::abs(roots[root_index].tca.instant - work.stored[stored_index]->tca.instant);
              const double seconds = std::chrono::duration<double>(gap).count();
              if (seconds <= allowance) {
                candidates.push_back(
                    {seconds, roots[root_index].tca.instant.time_since_epoch().count(),
                     work.stored[stored_index]->tca.instant.time_since_epoch().count(), root_index, stored_index});
              }
            }
          }
          std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
            if (a.gap != b.gap) {
              return a.gap < b.gap;
            }
            if (a.root_ms != b.root_ms) {
              return a.root_ms < b.root_ms;
            }
            return a.stored_ms < b.stored_ms;
          });
          for (const Candidate& candidate : candidates) {
            if (stored_of_root[candidate.root] >= 0 || root_of_stored[candidate.stored] >= 0) {
              continue;
            }
            stored_of_root[candidate.root] = static_cast<int>(candidate.stored);
            root_of_stored[candidate.stored] = static_cast<int>(candidate.root);
          }

          std::vector<std::size_t> emission(roots.size());
          for (std::size_t index = 0; index < roots.size(); ++index) {
            emission[index] = index;
          }
          std::sort(emission.begin(), emission.end(), [&](std::size_t a, std::size_t b) {
            return roots[a].tca.instant < roots[b].tca.instant;
          });
          for (std::size_t index : emission) {
            Draft draft = make_draft(roots[index], *work.primary->elements, *work.secondary->elements,
                                     reference_ephemerides, configuration, run_start);
            if (stored_of_root[index] >= 0) {
              draft.approach.id = work.stored[static_cast<std::size_t>(stored_of_root[index])]->id;
              draft.needs_id = false;
            } else {
              draft.needs_id = true;
            }
            work.drafts.push_back(std::move(draft));
          }
          for (std::size_t stored_index = 0; stored_index < work.stored.size(); ++stored_index) {
            if (root_of_stored[stored_index] >= 0) {
              continue;
            }
            work.removals.push_back({work.stored[stored_index],
                                     unmatched_cause(*work.stored[stored_index], work.primary->elements,
                                                     work.secondary->elements, run_start)});
          }
        }
      }
      works.push_back(std::move(work));
    }
  }

  std::vector<OutItem> items;
  std::uint64_t omissions = 0;
  for (const Work& work : works) {
    if (work.primary->failed || work.secondary->failed) {
      ++omissions;
      for (const CloseApproach* approach : work.stored) {
        items.push_back({*approach, false, false});
      }
      continue;
    }
    for (const Draft& draft : work.drafts) {
      items.push_back({draft.approach, draft.needs_id, true});
    }
    ended.insert(ended.end(), work.removals.begin(), work.removals.end());
  }

  std::uint64_t next_id = 1;
  for (const CloseApproach& approach : previous) {
    if (approach.id.value >= next_id) {
      next_id = approach.id.value + 1;
    }
  }
  for (OutItem& item : items) {
    if (item.needs_id) {
      item.approach.id = CloseApproachId{next_id};
      ++next_id;
    }
  }

  ScreeningResult result;
  result.summary.propagation_omissions = omissions;
  result.close_approaches.reserve(items.size());
  for (const OutItem& item : items) {
    result.close_approaches.push_back(item.approach);
    if (!item.admission) {
      continue;
    }
    ++result.summary.admissions;
    if (item.approach.reference_miss_distance) {
      ++result.summary.reference_covered;
    } else {
      ++result.summary.reference_gaps;
    }
  }

  for (const CloseApproach& approach : result.close_approaches) {
    if (approach.alert) {
      result.alert_list.push_back(to_alert(approach));
    }
  }
  std::sort(result.alert_list.begin(), result.alert_list.end(), alert_before);
  for (const Alert& alert : result.alert_list) {
    if (alert.priority == AlertPriority::critical) {
      ++result.summary.critical_alerts;
    } else {
      ++result.summary.watch_alerts;
    }
  }

  std::unordered_map<std::uint64_t, const CloseApproach*> previous_by_id;
  previous_by_id.reserve(previous.size());
  for (const CloseApproach& approach : previous) {
    previous_by_id.emplace(approach.id.value, &approach);
  }
  auto began_from = [](const CloseApproach& approach) {
    AlertBegan began;
    began.id = approach.id;
    began.primary = approach.primary;
    began.secondary = approach.secondary;
    began.tca = approach.tca;
    began.authoritative_miss_distance = approach.authoritative_miss_distance();
    began.priority = *approach.alert;
    return began;
  };
  for (const CloseApproach& approach : result.close_approaches) {
    const auto found = previous_by_id.find(approach.id.value);
    if (found == previous_by_id.end()) {
      if (approach.alert) {
        result.transitions.emplace_back(began_from(approach));
      }
      continue;
    }
    const CloseApproach& old = *found->second;
    if (!old.alert && approach.alert) {
      result.transitions.emplace_back(began_from(approach));
    } else if (old.alert && !approach.alert) {
      AlertEnded ended_alert;
      ended_alert.id = approach.id;
      ended_alert.primary = approach.primary;
      ended_alert.secondary = approach.secondary;
      ended_alert.tca = approach.tca;
      ended_alert.authoritative_miss_distance = approach.authoritative_miss_distance();
      ended_alert.cause = AlertEndCause::threshold;
      result.transitions.emplace_back(ended_alert);
    } else if (old.alert && approach.alert && *old.alert != *approach.alert) {
      AlertPriorityChanged changed;
      changed.id = approach.id;
      changed.primary = approach.primary;
      changed.secondary = approach.secondary;
      changed.tca = approach.tca;
      changed.authoritative_miss_distance = approach.authoritative_miss_distance();
      changed.from = *old.alert;
      changed.to = *approach.alert;
      result.transitions.emplace_back(changed);
    }
  }
  for (const Removal& removal : ended) {
    if (!removal.approach->alert) {
      continue;
    }
    AlertEnded ended_alert;
    ended_alert.id = removal.approach->id;
    ended_alert.primary = removal.approach->primary;
    ended_alert.secondary = removal.approach->secondary;
    ended_alert.tca = removal.approach->tca;
    ended_alert.authoritative_miss_distance = removal.approach->authoritative_miss_distance();
    ended_alert.cause = removal.cause;
    result.transitions.emplace_back(ended_alert);
  }
  std::sort(result.transitions.begin(), result.transitions.end(),
            [](const AlertTransition& left, const AlertTransition& right) {
              return transition_id(left) < transition_id(right);
            });
  return result;
}

}
