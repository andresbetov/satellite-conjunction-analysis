#include "conjunction/screening/screen.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void check(bool condition, const char* name) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++g_failures;
  }
}

using conjunction::AlertPriority;
using conjunction::CatalogNumber;
using conjunction::CloseApproach;
using conjunction::ElementSet;
using conjunction::ElementSetClass;
using conjunction::EphemerisSample;
using conjunction::Kilometers;
using conjunction::OperatorConfiguration;
using conjunction::Propagator;
using conjunction::ReferenceEphemeris;
using conjunction::UtcTime;
using conjunction::Vec3;
using conjunction::screening::AlertBegan;
using conjunction::screening::AlertEndCause;
using conjunction::screening::AlertEnded;
using conjunction::screening::AlertPriorityChanged;
using conjunction::screening::ScreeningResult;

constexpr double k_pi = 3.14159265358979323846;

UtcTime run_start() {
  using namespace std::chrono;
  return UtcTime{sys_days{year{2025} / November / 28} + 20h + 1min + 44s};
}

ElementSet iss(std::uint32_t id) {
  ElementSet element;
  element.catalog_number = CatalogNumber{id};
  element.epoch = run_start();
  element.element_set_class = ElementSetClass::standard;
  element.propagator = Propagator::sgp4;
  element.mean_motion_rev_per_day = 15.49193835;
  element.eccentricity = 0.0003723;
  element.inclination_rad = 51.6312 * k_pi / 180.0;
  element.raan_rad = 206.3646 * k_pi / 180.0;
  element.arg_of_perigee_rad = 184.1118 * k_pi / 180.0;
  element.mean_anomaly_rad = 175.9840 * k_pi / 180.0;
  element.bstar = 0.00015237;
  return element;
}

ElementSet crossing(std::uint32_t id, double inclination, double anomaly) {
  ElementSet element;
  element.catalog_number = CatalogNumber{id};
  element.epoch = run_start();
  element.propagator = Propagator::sgp4;
  element.mean_motion_rev_per_day = 15.5;
  element.eccentricity = 0.001;
  element.inclination_rad = inclination;
  element.raan_rad = 0.4;
  element.arg_of_perigee_rad = 0.3;
  element.mean_anomaly_rad = anomaly;
  element.bstar = 0.0001;
  return element;
}

OperatorConfiguration watch(std::initializer_list<std::uint32_t> primaries, double threshold_km = 5.0) {
  OperatorConfiguration configuration;
  configuration.threshold = Kilometers{threshold_km};
  for (std::uint32_t primary : primaries) {
    configuration.primaries.push_back(CatalogNumber{primary});
  }
  return configuration;
}

CloseApproach stored_alert(std::uint64_t id, std::uint32_t primary, std::uint32_t secondary, UtcTime tca,
                           double miss_km) {
  CloseApproach approach;
  approach.id = conjunction::CloseApproachId{id};
  approach.primary = CatalogNumber{primary};
  approach.secondary = CatalogNumber{secondary};
  approach.tca = tca;
  approach.catalog_miss_distance = Kilometers{miss_km};
  approach.alert = AlertPriority::critical;
  return approach;
}

const AlertEnded* ended_for(const ScreeningResult& result, std::uint64_t id) {
  for (const auto& transition : result.transitions) {
    if (const auto* ended = std::get_if<AlertEnded>(&transition); ended != nullptr && ended->id.value == id) {
      return ended;
    }
  }
  return nullptr;
}

double speed(Vec3 velocity) {
  return std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z);
}

void expect_same_snapshot(const ScreeningResult& first, const ScreeningResult& second) {
  check(second.close_approaches.size() == first.close_approaches.size(), "rerun keeps every close approach");
  check(second.transitions.empty(), "rerun emits no transition");
  for (std::size_t index = 0; index < first.close_approaches.size() && index < second.close_approaches.size();
       ++index) {
    const CloseApproach& before = first.close_approaches[index];
    const CloseApproach& after = second.close_approaches[index];
    check(after.id == before.id, "rerun keeps the id");
    check(after.tca.instant == before.tca.instant, "rerun keeps the TCA");
    check(after.catalog_miss_distance.value == before.catalog_miss_distance.value, "rerun keeps the catalog miss");
    check(after.reference_miss_distance.has_value() == before.reference_miss_distance.has_value(),
          "rerun keeps reference presence");
    if (after.reference_miss_distance && before.reference_miss_distance) {
      check(after.reference_miss_distance->value == before.reference_miss_distance->value,
            "rerun keeps the reference miss");
    }
    check(after.alert == before.alert, "rerun keeps the alert");
  }
}

void test_empty() {
  const OperatorConfiguration configuration{};
  const ScreeningResult result = conjunction::screening::screen(configuration, {}, {}, {}, {});
  check(result.close_approaches.empty() && result.alert_list.empty() && result.transitions.empty(),
        "empty input stays empty");
  check(result.summary.admissions == 0 && result.summary.propagation_omissions == 0 &&
            result.summary.critical_alerts == 0 && result.summary.watch_alerts == 0 &&
            result.summary.reference_covered == 0 && result.summary.reference_gaps == 0,
        "empty input summary stays zero");
}

void test_identical() {
  const auto primary = iss(25544);
  const auto secondary = iss(25545);
  const std::vector<ElementSet> catalog{primary, secondary};
  const auto configuration = watch({25544});
  const ScreeningResult result = conjunction::screening::screen(configuration, catalog, {}, {}, run_start());
  check(result.close_approaches.size() == 1, "identical elements admit one close approach");
  if (result.close_approaches.empty()) {
    return;
  }
  const CloseApproach& approach = result.close_approaches.front();
  check(approach.catalog_miss_distance.value < 1e-6, "identical catalog miss is under 1e-6 km");
  check(approach.tca.instant == run_start().instant, "identical TCA equals run_start");
  check(approach.alert == AlertPriority::critical, "identical approach is critical");
  check(std::abs(approach.primary_element_set_age.count()) <= 1, "primary age is near zero");
  check(std::abs(approach.secondary_element_set_age.count()) <= 1, "secondary age is near zero");
  check(!approach.short_term_probability.has_value(), "identical approach has no short-term probability");
  check(result.summary.admissions == 1 && result.summary.propagation_omissions == 0 &&
            result.summary.critical_alerts == 1 && result.summary.watch_alerts == 0 &&
            result.summary.reference_covered == 0 && result.summary.reference_gaps == 1,
        "identical summary counts the admission, the critical alert, and the reference gap");
  check(result.alert_list.size() == 1 && result.alert_list.front().id == approach.id, "identical alert is listed");
  check(result.transitions.size() == 1, "identical run begins one alert");
  if (result.transitions.size() == 1) {
    const auto* began = std::get_if<AlertBegan>(&result.transitions.front());
    check(began != nullptr && began->id == approach.id && began->priority == AlertPriority::critical &&
              began->authoritative_miss_distance.value < 1e-6,
          "began names the new critical alert");
  }

  const ScreeningResult again = conjunction::screening::screen(configuration, catalog, {}, result.close_approaches, run_start());
  expect_same_snapshot(result, again);
}

void test_phase_gate() {
  auto inside_secondary = iss(25545);
  auto outside_secondary = iss(25545);
  inside_secondary.mean_anomaly_rad += 0.003;
  outside_secondary.mean_anomaly_rad += 0.012;
  const auto configuration = watch({25544});
  const std::vector<ElementSet> inside_catalog{iss(25544), inside_secondary};
  const std::vector<ElementSet> outside_catalog{iss(25544), outside_secondary};
  const ScreeningResult inside = conjunction::screening::screen(configuration, inside_catalog, {}, {}, run_start());
  const ScreeningResult outside = conjunction::screening::screen(configuration, outside_catalog, {}, {}, run_start());
  check(!inside.close_approaches.empty(), "phase offset 0.003 rad inside the gate is admitted");
  bool misses_inside = !inside.close_approaches.empty();
  for (const CloseApproach& approach : inside.close_approaches) {
    if (!(approach.catalog_miss_distance.value > 20.0 && approach.catalog_miss_distance.value < 21.0)) {
      misses_inside = false;
    }
  }
  check(misses_inside, "phase offset 0.003 rad misses stay near 20.4 km");
  check(outside.close_approaches.empty(), "phase offset 0.012 rad outside the gate is not admitted");
}

void test_reference_geometry() {
  const std::vector<ElementSet> catalog{iss(25544), iss(25545)};
  const auto configuration = watch({25544});
  ReferenceEphemeris far;
  far.primary = CatalogNumber{25544};
  const Vec3 far_position{1.0e6, 0.0, 0.0};
  far.samples.push_back(EphemerisSample{run_start(), far_position, {}});
  far.samples.push_back(
      EphemerisSample{UtcTime{run_start().instant + std::chrono::seconds{60}}, far_position, {}});
  const ScreeningResult covered = conjunction::screening::screen(configuration, catalog, std::span<const ReferenceEphemeris>(&far, 1), {}, run_start());
  check(covered.close_approaches.size() == 1, "far reference still admits the catalog root");
  if (!covered.close_approaches.empty()) {
    const CloseApproach& approach = covered.close_approaches.front();
    check(approach.reference_miss_distance.has_value(), "far reference miss is present");
    check(!approach.alert.has_value(), "far reference miss suppresses the alert");
    check(covered.summary.reference_covered == 1 && covered.summary.reference_gaps == 0,
          "far reference counts as covered");
    check(approach.catalog_miss_distance.value < 1e-6, "catalog miss stays the element-set range");
  }

  ReferenceEphemeris shifted = far;
  shifted.samples[0].position_km.x += 100.0;
  shifted.samples[1].position_km.x += 100.0;
  const ScreeningResult moved = conjunction::screening::screen(configuration, catalog, std::span<const ReferenceEphemeris>(&shifted, 1), {}, run_start());
  if (!covered.close_approaches.empty() && !moved.close_approaches.empty() &&
      covered.close_approaches.front().reference_miss_distance &&
      moved.close_approaches.front().reference_miss_distance) {
    const double delta = std::abs(moved.close_approaches.front().reference_miss_distance->value -
                                  covered.close_approaches.front().reference_miss_distance->value);
    check(std::abs(delta - 100.0) < 1.0, "moving the reference 100 km along x changes the miss by about 100 km");
  } else {
    check(false, "moving the reference 100 km along x changes the miss by about 100 km");
  }

  ReferenceEphemeris gap;
  gap.primary = CatalogNumber{25544};
  gap.samples.push_back(EphemerisSample{UtcTime{run_start().instant - std::chrono::hours{1}}, far_position, {}});
  gap.samples.push_back(
      EphemerisSample{UtcTime{run_start().instant - std::chrono::milliseconds{1}}, far_position, {}});
  const ScreeningResult gapped = conjunction::screening::screen(configuration, catalog, std::span<const ReferenceEphemeris>(&gap, 1), {}, run_start());
  check(gapped.close_approaches.size() == 1 && gapped.close_approaches.front().alert == AlertPriority::critical &&
            !gapped.close_approaches.front().reference_miss_distance.has_value() &&
            gapped.summary.reference_gaps == 1 && gapped.summary.reference_covered == 0,
        "a table ending 1 ms before run_start leaves a gap and the catalog alert stands");

  const std::vector<ReferenceEphemeris> gap_then_cover{gap, far};
  const ScreeningResult first_table = conjunction::screening::screen(
      configuration, catalog, gap_then_cover, {}, run_start());
  check(first_table.close_approaches.size() == 1 && first_table.close_approaches.front().alert == AlertPriority::critical &&
            !first_table.close_approaches.front().reference_miss_distance.has_value() &&
            first_table.summary.reference_gaps == 1 && first_table.summary.reference_covered == 0,
        "the first table is used when a later table covers TCA");
}

void test_teme_frame() {
  const std::vector<ElementSet> catalog{iss(25544), iss(25545)};
  const auto configuration = watch({25544});
  ReferenceEphemeris origin;
  origin.primary = CatalogNumber{25544};
  origin.samples.push_back(EphemerisSample{run_start(), Vec3{0.0, 0.0, 0.0}, Vec3{0.0, 0.0, 0.0}});
  const ScreeningResult result =
      conjunction::screening::screen(configuration, catalog, std::span<const ReferenceEphemeris>(&origin, 1), {}, run_start());
  check(result.close_approaches.size() == 1, "TEME check admits the epoch root");
  if (result.close_approaches.empty()) {
    return;
  }
  const Vec3 position = result.close_approaches.front().relative_state.position_km;
  const Vec3 teme{-6093.142558082608, -3019.967731984591, -0.004120172250};
  const double magnitude = std::sqrt(position.x * position.x + position.y * position.y + position.z * position.z);
  const double published = std::sqrt(teme.x * teme.x + teme.y * teme.y + teme.z * teme.z);
  check(std::abs(magnitude - published) <= 1e-4, "GCRF relative position keeps the published TEME magnitude");
  check(std::abs(position.x - teme.x) > 1.0 || std::abs(position.y - teme.y) > 1.0 ||
            std::abs(position.z - teme.z) > 1.0,
        "GCRF relative position differs from the TEME vector");
}

void test_decay() {
  auto decayed = iss(25545);
  decayed.decay_epoch = run_start();
  const std::vector<ElementSet> catalog{iss(25544), decayed};
  const auto configuration = watch({25544});
  const UtcTime tca{run_start().instant + std::chrono::hours{1}};
  const CloseApproach previous = stored_alert(4, 25544, 25545, tca, 0.4);
  const ScreeningResult result = conjunction::screening::screen(configuration, catalog, {}, std::span<const CloseApproach>(&previous, 1), run_start());
  const AlertEnded* ended = ended_for(result, 4);
  check(result.close_approaches.empty() && ended != nullptr && ended->cause == AlertEndCause::decay,
        "decay_epoch at run_start removes a stored alert with cause decay");
  check(result.summary.propagation_omissions == 0, "decay does not increment omissions");
  if (ended != nullptr) {
    check(ended->tca.instant == previous.tca.instant && ended->authoritative_miss_distance.value == 0.4,
          "decay end keeps the stored TCA and authoritative miss");
  }
}

void test_freeze_on_bad_eccentricity() {
  auto broken = iss(25545);
  broken.eccentricity = 1.5;
  const std::vector<ElementSet> catalog{iss(25544), broken};
  const auto configuration = watch({25544});
  CloseApproach previous = stored_alert(8, 25544, 25545, UtcTime{run_start().instant + std::chrono::hours{2}}, 1.25);
  previous.alert = AlertPriority::watch;
  const ScreeningResult result = conjunction::screening::screen(configuration, catalog, {}, std::span<const CloseApproach>(&previous, 1), run_start());
  check(result.close_approaches.size() == 1, "eccentricity 1.5 freezes the stored close approach");
  if (!result.close_approaches.empty()) {
    const CloseApproach& frozen = result.close_approaches.front();
    check(frozen.id == previous.id && frozen.tca.instant == previous.tca.instant &&
              frozen.catalog_miss_distance.value == previous.catalog_miss_distance.value &&
              frozen.alert == AlertPriority::watch,
          "frozen approach keeps the stored alert");
  }
  check(result.summary.propagation_omissions == 1, "eccentricity 1.5 increments omissions by one");
  check(ended_for(result, 8) == nullptr && result.transitions.empty(), "a freeze emits no end transition");
}

void test_primary_removed() {
  const std::vector<ElementSet> catalog{iss(7), iss(8)};
  const auto configuration = watch({99});
  const CloseApproach previous = stored_alert(3, 7, 8, run_start(), 0.2);
  const ScreeningResult result = conjunction::screening::screen(configuration, catalog, {}, std::span<const CloseApproach>(&previous, 1), run_start());
  const AlertEnded* ended = ended_for(result, 3);
  check(result.close_approaches.empty() && ended != nullptr && ended->cause == AlertEndCause::primary_removed,
        "a primary left out of the configuration ends with primary_removed");
}

void test_secondary_absent() {
  const std::vector<ElementSet> catalog{iss(7)};
  const auto configuration = watch({7});
  const CloseApproach previous = stored_alert(5, 7, 8, run_start(), 0.2);
  const ScreeningResult result = conjunction::screening::screen(configuration, catalog, {}, std::span<const CloseApproach>(&previous, 1), run_start());
  const AlertEnded* ended = ended_for(result, 5);
  check(result.close_approaches.empty() && ended != nullptr && ended->cause == AlertEndCause::secondary_absent,
        "a secondary missing from the catalog ends with secondary_absent");
  check(result.summary.propagation_omissions == 0, "a missing secondary is not an omission");
}

void test_window_and_identity() {
  const std::vector<ElementSet> catalog{iss(7), iss(8)};
  const auto configuration = watch({7});
  const CloseApproach outside = stored_alert(3, 7, 8, UtcTime{run_start().instant - std::chrono::hours{48}}, 0.3);
  const ScreeningResult window = conjunction::screening::screen(configuration, catalog, {}, std::span<const CloseApproach>(&outside, 1), run_start());
  const AlertEnded* window_end = ended_for(window, 3);
  check(window_end != nullptr && window_end->cause == AlertEndCause::screening_window,
        "a stored TCA before the window ends with screening_window");

  const CloseApproach unmatched = stored_alert(6, 7, 8, UtcTime{run_start().instant + std::chrono::hours{2}}, 0.3);
  const ScreeningResult replaced = conjunction::screening::screen(configuration, catalog, {}, std::span<const CloseApproach>(&unmatched, 1), run_start());
  const AlertEnded* unmatched_end = ended_for(replaced, 6);
  check(unmatched_end != nullptr && unmatched_end->cause == AlertEndCause::no_matching_root,
        "a stored TCA outside the allowance ends with no_matching_root");
  bool new_id = false;
  for (const CloseApproach& approach : replaced.close_approaches) {
    if (approach.id.value != 6) {
      new_id = true;
    }
  }
  check(new_id, "the new root gets a new id");

  const CloseApproach nearby = stored_alert(6, 7, 8, UtcTime{run_start().instant + std::chrono::minutes{5}}, 0.3);
  const ScreeningResult kept = conjunction::screening::screen(configuration, catalog, {}, std::span<const CloseApproach>(&nearby, 1), run_start());
  check(kept.close_approaches.size() == 1 && kept.close_approaches.front().id.value == 6,
        "a stored TCA 5 minutes from the new root keeps the id");
  check(ended_for(kept, 6) == nullptr, "a kept identity does not end");
}

void test_two_primaries_and_alone() {
  const std::vector<ElementSet> catalog{iss(1), iss(2)};
  const auto both = watch({1, 2});
  const ScreeningResult mutual = conjunction::screening::screen(both, catalog, {}, {}, run_start());
  check(mutual.close_approaches.size() == 2 && mutual.alert_list.size() == 2, "two primaries produce two directed alerts");
  bool forward = false;
  bool reverse = false;
  for (const CloseApproach& approach : mutual.close_approaches) {
    forward = forward || (approach.primary.value == 1 && approach.secondary.value == 2 && approach.alert.has_value());
    reverse = reverse || (approach.primary.value == 2 && approach.secondary.value == 1 && approach.alert.has_value());
  }
  check(forward && reverse, "each directed pair is alerted");

  const std::vector<ElementSet> alone_catalog{iss(1)};
  const ScreeningResult alone = conjunction::screening::screen(watch({1}), alone_catalog, {}, {}, run_start());
  check(alone.close_approaches.empty() && alone.alert_list.empty() && alone.transitions.empty() &&
            alone.summary.admissions == 0 && alone.summary.propagation_omissions == 0,
        "a primary alone in the catalog produces nothing");
}

void test_threshold_keeps_identity() {
  auto secondary = iss(25545);
  secondary.mean_anomaly_rad += 0.003;
  const std::vector<ElementSet> catalog{iss(25544), secondary};
  const auto configuration = watch({25544});
  const ScreeningResult discovered = conjunction::screening::screen(configuration, catalog, {}, {}, run_start());
  check(!discovered.close_approaches.empty(), "threshold case finds the gated phase offset");
  if (discovered.close_approaches.empty()) {
    return;
  }
  const CloseApproach& root = discovered.close_approaches.front();
  CloseApproach previous = stored_alert(9, 25544, 25545, root.tca, 0.2);
  const ScreeningResult refreshed = conjunction::screening::screen(configuration, catalog, {}, std::span<const CloseApproach>(&previous, 1), run_start());
  const CloseApproach* kept = nullptr;
  for (const CloseApproach& approach : refreshed.close_approaches) {
    if (approach.id.value == 9) {
      kept = &approach;
    }
  }
  const AlertEnded* ended = ended_for(refreshed, 9);
  check(kept != nullptr && !kept->alert.has_value(), "a miss between the threshold and the gate keeps the close approach and drops the alert");
  check(ended != nullptr && ended->cause == AlertEndCause::threshold, "the dropped alert ends with cause threshold");
  if (kept != nullptr && ended != nullptr) {
    check(kept->catalog_miss_distance.value > 5.0 && kept->catalog_miss_distance.value <= 50.0,
          "the refreshed miss is between the threshold and the gate");
    check(ended->authoritative_miss_distance.value == kept->authoritative_miss_distance().value &&
              ended->tca.instant == kept->tca.instant,
          "a threshold end uses the new TCA and authoritative miss");
  }
}

void test_high_catalog_numbers_and_class() {
  auto primary = iss(100000);
  auto secondary = iss(100001);
  primary.element_set_class = ElementSetClass::supplemental;
  secondary.element_set_class = ElementSetClass::supplemental;
  const std::vector<ElementSet> catalog{primary, secondary};
  const ScreeningResult result = conjunction::screening::screen(watch({100000}), catalog, {}, {}, run_start());
  check(result.close_approaches.size() == 1, "catalog numbers 100000 and 100001 work");
  if (!result.close_approaches.empty()) {
    check(result.close_approaches.front().primary.value == 100000 &&
              result.close_approaches.front().secondary.value == 100001,
          "high catalog numbers are stored on the close approach");
    check(result.close_approaches.front().primary_class == ElementSetClass::supplemental &&
              result.close_approaches.front().secondary_class == ElementSetClass::supplemental,
          "supplemental element-set class is copied through");
  }
}

ElementSet geo(std::uint32_t id) {
  ElementSet element = iss(id);
  element.propagator = Propagator::sdp4;
  element.mean_motion_rev_per_day = 1.00273791;
  element.eccentricity = 0.0002;
  element.inclination_rad = 0.05;
  element.raan_rad = 1.2;
  element.arg_of_perigee_rad = 0.4;
  element.mean_anomaly_rad = 2.1;
  element.bstar = 1.0e-6;
  return element;
}

void test_priority_change_and_deep_space() {
  const std::vector<ElementSet> catalog{iss(25544), iss(25545)};
  CloseApproach previous = stored_alert(6, 25544, 25545, run_start(), 3.0);
  previous.alert = AlertPriority::watch;
  const ScreeningResult changed =
      conjunction::screening::screen(watch({25544}), catalog, {}, std::span<const CloseApproach>(&previous, 1), run_start());
  check(changed.close_approaches.size() == 1 && changed.close_approaches.front().id.value == 6 &&
            changed.close_approaches.front().alert == AlertPriority::critical,
        "a stored watch identity becomes critical when the miss falls to zero");
  check(changed.transitions.size() == 1, "a priority change is one transition");
  if (changed.transitions.size() == 1) {
    const auto* priority = std::get_if<AlertPriorityChanged>(&changed.transitions.front());
    check(priority != nullptr && priority->id.value == 6 && priority->from == AlertPriority::watch &&
              priority->to == AlertPriority::critical,
          "the transition names the priority change");
  }

  const std::vector<ElementSet> deep{geo(40000), geo(40001)};
  const ScreeningResult geostationary = conjunction::screening::screen(watch({40000}), deep, {}, {}, run_start());
  check(geostationary.close_approaches.size() == 1 &&
            geostationary.close_approaches.front().catalog_miss_distance.value < 1e-6 &&
            geostationary.summary.propagation_omissions == 0,
        "identical deep-space element sets admit one catalog miss under 1e-6 km");
}

void test_crossing_probabilities_and_tie() {
  const std::vector<ElementSet> catalog{crossing(1, 0.9, 0.2), crossing(2, 0.95, 0.2002)};
  const auto configuration = watch({1});
  const ScreeningResult result = conjunction::screening::screen(configuration, catalog, {}, {}, run_start());
  const CloseApproach* watched = nullptr;
  for (const CloseApproach& approach : result.close_approaches) {
    if (std::abs(approach.catalog_miss_distance.value - 4.503) < 0.02) {
      watched = &approach;
    }
  }
  check(watched != nullptr && watched->alert == AlertPriority::watch, "a 4.503 km miss at the default 10 m radius stays watch");
  if (watched != nullptr && watched->short_term_probability) {
    const double assumed = watched->short_term_probability->assumed;
    const double maximum = watched->short_term_probability->maximum;
    check(speed(watched->relative_state.velocity_km_s) > 1e-9 && assumed > 0.0 && assumed <= 1.0 && maximum > 0.0 &&
              maximum <= 1.0,
          "a crossing pair with non-zero relative speed carries both probabilities in (0, 1]");
  } else {
    check(false, "a crossing pair with non-zero relative speed carries both probabilities in (0, 1]");
  }

  check(result.close_approaches.size() >= 2, "one pair produces two roots");
  bool distinct = result.close_approaches.size() >= 2;
  for (std::size_t index = 1; index < result.close_approaches.size(); ++index) {
    distinct = distinct && result.close_approaches[index].id != result.close_approaches[index - 1].id;
  }
  check(distinct, "the two roots have distinct ids");
  const ScreeningResult again = conjunction::screening::screen(configuration, catalog, {}, result.close_approaches, run_start());
  expect_same_snapshot(result, again);

  const double allowance_s = 0.25 * 86400.0 / 15.5;
  const CloseApproach* earlier = nullptr;
  const CloseApproach* later = nullptr;
  for (std::size_t index = 1; index < result.close_approaches.size(); ++index) {
    const auto gap = result.close_approaches[index].tca.instant - result.close_approaches[index - 1].tca.instant;
    const double half_s = std::chrono::duration<double>(gap).count() * 0.5;
    if (gap.count() % 2 == 0 && half_s <= allowance_s) {
      earlier = &result.close_approaches[index - 1];
      later = &result.close_approaches[index];
      break;
    }
  }
  check(earlier != nullptr && later != nullptr, "two roots lie inside one allowance of their midpoint");
  if (earlier == nullptr || later == nullptr) {
    return;
  }
  CloseApproach previous;
  previous.id = conjunction::CloseApproachId{42};
  previous.primary = CatalogNumber{1};
  previous.secondary = CatalogNumber{2};
  previous.tca = UtcTime{earlier->tca.instant + (later->tca.instant - earlier->tca.instant) / 2};
  const ScreeningResult tied = conjunction::screening::screen(configuration, catalog, {}, std::span<const CloseApproach>(&previous, 1), run_start());
  const CloseApproach* kept_earlier = nullptr;
  const CloseApproach* kept_later = nullptr;
  for (const CloseApproach& approach : tied.close_approaches) {
    if (approach.tca.instant == earlier->tca.instant) {
      kept_earlier = &approach;
    }
    if (approach.tca.instant == later->tca.instant) {
      kept_later = &approach;
    }
  }
  check(kept_earlier != nullptr && kept_earlier->id.value == 42, "the earlier root keeps the midpoint id");
  check(kept_later != nullptr && kept_later->id.value != 42, "the later root does not take the midpoint id");
}

}

int main() {
  test_empty();
  test_identical();
  test_phase_gate();
  test_reference_geometry();
  test_teme_frame();
  test_decay();
  test_freeze_on_bad_eccentricity();
  test_primary_removed();
  test_secondary_absent();
  test_window_and_identity();
  test_two_primaries_and_alone();
  test_threshold_keeps_identity();
  test_high_catalog_numbers_and_class();
  test_priority_change_and_deep_space();
  test_crossing_probabilities_and_tie();
  return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
