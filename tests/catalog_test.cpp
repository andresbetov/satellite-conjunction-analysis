#include "conjunction/catalog/refresh.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

int g_failures = 0;

void check(bool condition, const char* name) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++g_failures;
  }
}

using conjunction::CatalogNumber;
using conjunction::ElementSet;
using conjunction::ElementSetClass;
using conjunction::Propagator;
using conjunction::UtcTime;
using conjunction::catalog::GroupBody;
using conjunction::catalog::RefreshOutcome;
using conjunction::catalog::load_group_directory;
using conjunction::catalog::merge_groups;
using conjunction::catalog::query_values_in_hrefs;

constexpr double k_pi = std::numbers::pi;

std::string rec(
    std::uint32_t id,
    const char* epoch,
    const char* motion,
    const char* bstar = "0.0001",
    const char* extra = "") {
  std::string json = "{\"OBJECT_NAME\":\"SAT \\\"A\\u0042\\\"\",\"NORAD_CAT_ID\":";
  json += std::to_string(id);
  json += ",\"EPOCH\":\"";
  json += epoch;
  json += "\",\"MEAN_MOTION\":";
  json += motion;
  json += ",\"ECCENTRICITY\":0.001,\"INCLINATION\":51,\"RA_OF_ASC_NODE\":10,\"ARG_OF_PERICENTER\":20,"
          "\"MEAN_ANOMALY\":30,\"BSTAR\":";
  json += bstar;
  json += ",\"MEAN_MOTION_DOT\":6.108e-5,\"MEAN_MOTION_DDOT\":0";
  json += extra;
  json += "}";
  return json;
}

std::string arr(std::initializer_list<std::string> records) {
  std::string json = "[";
  bool first = true;
  for (const std::string& record : records) {
    if (!first) json += ",";
    first = false;
    json += record;
  }
  json += "]";
  return json;
}

std::optional<std::vector<GroupBody>> groups(std::initializer_list<GroupBody> items) {
  return std::vector<GroupBody>(items);
}

GroupBody standard_group(std::string json) {
  return GroupBody{ElementSetClass::standard, std::move(json)};
}

GroupBody supplemental_group(std::string json) {
  return GroupBody{ElementSetClass::supplemental, std::move(json)};
}

bool same_instant(const std::optional<UtcTime>& a, const std::optional<UtcTime>& b) {
  if (a.has_value() != b.has_value()) return false;
  return !a || a->instant == b->instant;
}

bool same_element(const ElementSet& a, const ElementSet& b) {
  return a.catalog_number == b.catalog_number && a.epoch.instant == b.epoch.instant &&
         a.element_set_class == b.element_set_class && a.propagator == b.propagator &&
         same_instant(a.decay_epoch, b.decay_epoch) && a.mean_motion_rev_per_day == b.mean_motion_rev_per_day &&
         a.eccentricity == b.eccentricity && a.inclination_rad == b.inclination_rad && a.raan_rad == b.raan_rad &&
         a.arg_of_perigee_rad == b.arg_of_perigee_rad && a.mean_anomaly_rad == b.mean_anomaly_rad && a.bstar == b.bstar &&
         a.mean_motion_dot == b.mean_motion_dot && a.mean_motion_ddot == b.mean_motion_ddot;
}

bool same_catalog(const std::vector<ElementSet>& got, const std::vector<ElementSet>& expected) {
  if (got.size() != expected.size()) return false;
  for (std::size_t i = 0; i < got.size(); ++i) {
    if (!same_element(got[i], expected[i])) return false;
  }
  return true;
}

ElementSet sample(std::uint32_t id, double bstar) {
  using namespace std::chrono;
  ElementSet element;
  element.catalog_number = CatalogNumber{id};
  element.epoch = UtcTime{sys_days{year{2024} / January / 1}};
  element.element_set_class = ElementSetClass::supplemental;
  element.propagator = Propagator::sdp4;
  element.decay_epoch = UtcTime{sys_days{year{2023} / May / 2}};
  element.mean_motion_rev_per_day = 1.2;
  element.eccentricity = 0.01;
  element.inclination_rad = 0.5;
  element.raan_rad = 0.6;
  element.arg_of_perigee_rad = 0.7;
  element.mean_anomaly_rad = 0.8;
  element.bstar = bstar;
  element.mean_motion_dot = -0.001;
  element.mean_motion_ddot = 0.00001;
  return element;
}

const ElementSet* find_id(const std::vector<ElementSet>& elements, std::uint32_t id) {
  for (const ElementSet& element : elements) {
    if (element.catalog_number.value == id) return &element;
  }
  return nullptr;
}

void test_accept_merge() {
  const auto result = merge_groups(
      {},
      groups({
          standard_group(arr({rec(20, "2024-06-01T00:00:00.000000", "15.5"), rec(10, "2024-06-01T00:00:00.000000", "15.5")})),
          supplemental_group(arr({rec(30, "2024-06-01T00:00:00.000000", "2.0")})),
      }));
  check(result.outcome == RefreshOutcome::applied, "a successful merge is applied");
  check(result.element_sets.size() == 3, "accepted merge keeps every catalog number");
  if (result.element_sets.size() == 3) {
    check(result.element_sets[0].catalog_number.value == 10 && result.element_sets[1].catalog_number.value == 20 &&
              result.element_sets[2].catalog_number.value == 30,
          "applied catalog is sorted by catalog number");
    check(result.element_sets[0].element_set_class == ElementSetClass::standard, "standard record keeps its class");
    check(result.element_sets[2].element_set_class == ElementSetClass::supplemental, "supplemental-only record stays supplemental");
    check(std::abs(result.element_sets[0].inclination_rad - 51.0 * k_pi / 180.0) < 1e-12, "inclination is stored in radians");
    check(std::abs(result.element_sets[0].mean_motion_dot - 6.108e-5) < 1e-15, "scientific notation is parsed");
    check(result.element_sets[0].propagator == Propagator::sgp4, "15.5 rev/day is sgp4");
    check(result.element_sets[2].propagator == Propagator::sdp4, "2 rev/day is sdp4");
  }
}

void test_ninety_percent() {
  std::vector<ElementSet> previous;
  previous.reserve(10);
  for (int id = 10; id >= 1; --id) {
    previous.push_back(sample(static_cast<std::uint32_t>(id), static_cast<double>(id) * 0.01));
  }

  std::vector<std::string> nine;
  for (std::uint32_t id = 1; id <= 9; ++id) nine.push_back(rec(id, "2024-06-01T00:00:00", "15.5"));
  const auto applied = merge_groups({}, groups({standard_group(arr({nine[0], nine[1], nine[2], nine[3], nine[4], nine[5], nine[6], nine[7], nine[8]}))}));
  check(applied.outcome == RefreshOutcome::applied && applied.element_sets.size() == 9, "nine records parse");

  const auto nine_of_ten = merge_groups(
      previous,
      groups({standard_group("[" + nine[0] + "," + nine[1] + "," + nine[2] + "," + nine[3] + "," + nine[4] + "," +
                             nine[5] + "," + nine[6] + "," + nine[7] + "," + nine[8] + "]")}));
  check(nine_of_ten.outcome == RefreshOutcome::applied, "9 of 10 applies");
  check(nine_of_ten.element_sets.size() == 9, "9 of 10 keeps nine catalog numbers");
  if (nine_of_ten.element_sets.size() == 9) {
    bool sorted = true;
    for (std::size_t i = 1; i < nine_of_ten.element_sets.size(); ++i) {
      if (!(nine_of_ten.element_sets[i - 1].catalog_number < nine_of_ten.element_sets[i].catalog_number)) sorted = false;
    }
    check(sorted, "9 of 10 result is sorted");
  }

  std::vector<std::string> eight;
  for (std::uint32_t id = 1; id <= 8; ++id) eight.push_back(rec(id, "2024-06-01T00:00:00", "15.5"));
  const auto eight_of_ten = merge_groups(
      previous,
      groups({standard_group("[" + eight[0] + "," + eight[1] + "," + eight[2] + "," + eight[3] + "," + eight[4] + "," +
                             eight[5] + "," + eight[6] + "," + eight[7] + "]")}));
  check(eight_of_ten.outcome == RefreshOutcome::rejected, "8 of 10 rejects");
  check(same_catalog(eight_of_ten.element_sets, previous), "8 of 10 keeps previous order and values");

  const auto collapsed = merge_groups(
      previous,
      groups({standard_group("[" + eight[0] + "," + eight[1] + "," + eight[2] + "," + eight[3] + "," + eight[4] + "," +
                             eight[5] + "," + eight[6] + "," + eight[7] + "," +
                             rec(1, "2024-01-01T00:00:00", "15.5", "0.2") + "]")}));
  check(collapsed.outcome == RefreshOutcome::rejected, "8 unique catalog numbers of 10 rejects");
  check(same_catalog(collapsed.element_sets, previous), "collapsed 8 of 10 keeps previous");
}

void test_empty_previous_and_failed_fetch() {
  const auto applied = merge_groups({}, groups({standard_group(arr({rec(7, "2024-06-01T00:00:00", "15.5")}))}));
  check(applied.outcome == RefreshOutcome::applied && applied.element_sets.size() == 1, "empty previous applies a small set");

  const auto empty_applied = merge_groups({}, groups({}));
  check(empty_applied.outcome == RefreshOutcome::applied && empty_applied.element_sets.empty(),
        "empty previous applies an empty successful fetch");

  const std::vector<ElementSet> previous{sample(3, 0.3), sample(1, 0.1), sample(2, 0.2)};
  const auto failed = merge_groups(previous, std::nullopt);
  check(failed.outcome == RefreshOutcome::rejected, "failed fetch rejects");
  check(same_catalog(failed.element_sets, previous), "failed fetch keeps previous order and values");

  const auto failed_empty = merge_groups({}, std::nullopt);
  check(failed_empty.outcome == RefreshOutcome::rejected && failed_empty.element_sets.empty(),
        "failed fetch rejects even when previous is empty");
}

void test_supplemental_replaces_older() {
  const auto result = merge_groups(
      {},
      groups({
          standard_group(arr({rec(42, "2024-06-01T00:00:00", "15.5", "0.2", ",\"INCLINATION\":40")})),
          supplemental_group(arr({rec(42, "2024-01-01T00:00:00", "14.0", "0.9", ",\"INCLINATION\":70")})),
      }));
  check(result.outcome == RefreshOutcome::applied && result.element_sets.size() == 1, "supplemental replacement keeps one record");
  if (result.element_sets.size() == 1) {
    const ElementSet& element = result.element_sets[0];
    check(element.element_set_class == ElementSetClass::supplemental, "replacement class is supplemental");
    check(element.bstar == 0.9, "older supplemental replaces the standard record");
    check(std::abs(element.inclination_rad - 70.0 * k_pi / 180.0) < 1e-12, "replacement keeps the supplemental record whole");
    using namespace std::chrono;
    const UtcTime january{sys_days{year{2024} / January / 1}};
    check(element.epoch.instant == january.instant, "replacement keeps the older supplemental epoch");
  }
}

void test_latest_epoch_and_equal_epoch() {
  const auto latest = merge_groups(
      {},
      groups({
          standard_group(arr({rec(5, "2024-01-01T00:00:00", "15.5", "0.1")})),
          standard_group(arr({rec(5, "2024-06-01T00:00:00", "15.5", "0.2")})),
      }));
  check(latest.outcome == RefreshOutcome::applied && latest.element_sets.size() == 1, "two standard groups merge to one");
  if (!latest.element_sets.empty()) {
    check(latest.element_sets[0].bstar == 0.2, "later standard epoch wins");
  }

  const auto equal_across = merge_groups(
      {},
      groups({
          standard_group(arr({rec(5, "2024-06-01T00:00:00", "15.5", "0.11")})),
          standard_group(arr({rec(5, "2024-06-01T00:00:00", "15.5", "0.22")})),
      }));
  check(!equal_across.element_sets.empty() && equal_across.element_sets[0].bstar == 0.11,
        "equal epoch across standard groups keeps the first");

  const auto equal_within = merge_groups(
      {},
      groups({standard_group(arr({rec(5, "2024-06-01T00:00:00", "15.5", "0.15"), rec(5, "2024-06-01T00:00:00", "15.5", "0.25")}))}));
  check(!equal_within.element_sets.empty() && equal_within.element_sets[0].bstar == 0.15,
        "equal epoch within one group keeps the first record");

  const auto supplemental_equal = merge_groups(
      {},
      groups({
          supplemental_group(arr({rec(5, "2024-06-01T00:00:00", "15.5", "0.31")})),
          supplemental_group(arr({rec(5, "2024-06-01T00:00:00", "15.5", "0.32")})),
      }));
  check(!supplemental_equal.element_sets.empty() && supplemental_equal.element_sets[0].bstar == 0.31,
        "equal supplemental epoch keeps the first");

  const auto supplemental_newer = merge_groups(
      {},
      groups({
          supplemental_group(arr({rec(5, "2024-01-01T00:00:00", "15.5", "0.31")})),
          supplemental_group(arr({rec(5, "2024-06-01T00:00:00", "15.5", "0.32")})),
      }));
  check(!supplemental_newer.element_sets.empty() && supplemental_newer.element_sets[0].bstar == 0.32,
        "later supplemental epoch wins");
}

void test_catalog_number_and_epoch_truncation() {
  const auto result = merge_groups({}, groups({standard_group(arr({rec(100000, "2024-03-15T12:34:56.1239", "15.5")}))}));
  check(result.outcome == RefreshOutcome::applied && result.element_sets.size() == 1, "catalog number 100000 parses");
  if (!result.element_sets.empty()) {
    check(result.element_sets[0].catalog_number.value == 100000, "catalog number 100000 is kept whole");
    using namespace std::chrono;
    const UtcTime expected{sys_days{year{2024} / March / 15} + 12h + 34min + 56s + 123ms};
    check(result.element_sets[0].epoch.instant == expected.instant, "digits past milliseconds are dropped");
  }
}

void test_decay_date() {
  const auto dated = merge_groups(
      {},
      groups({standard_group(arr({rec(1, "2024-06-01T00:00:00", "15.5", "0.0001", ",\"DECAY_DATE\":\"2020-01-02\"")}))}));
  check(dated.outcome == RefreshOutcome::applied && !dated.element_sets.empty() && dated.element_sets[0].decay_epoch.has_value(),
        "decay date is kept");
  if (!dated.element_sets.empty() && dated.element_sets[0].decay_epoch) {
    using namespace std::chrono;
    const UtcTime midnight{sys_days{year{2020} / January / 2}};
    check(dated.element_sets[0].decay_epoch->instant == midnight.instant, "date-only decay is UTC midnight");
  }

  const auto timed = merge_groups(
      {},
      groups({standard_group(arr({rec(1, "2024-06-01T00:00:00Z", "15.5", "0.0001", ",\"DECAY_DATE\":\"2020-01-02T03:04:05.009+00:00\"")}))}));
  if (!timed.element_sets.empty() && timed.element_sets[0].decay_epoch) {
    using namespace std::chrono;
    const UtcTime expected{sys_days{year{2020} / January / 2} + 3h + 4min + 5s + 9ms};
    check(timed.element_sets[0].decay_epoch->instant == expected.instant, "decay timestamp keeps milliseconds");
    const UtcTime epoch{sys_days{year{2024} / June / 1}};
    check(timed.element_sets[0].epoch.instant == epoch.instant, "epoch accepts a Z suffix");
  } else {
    check(false, "decay timestamp parses");
  }

  const auto absent = merge_groups({}, groups({standard_group(arr({rec(1, "2024-06-01T00:00:00", "15.5")}))}));
  check(!absent.element_sets.empty() && !absent.element_sets[0].decay_epoch.has_value(), "omitted decay means no decay");

  const auto null_decay = merge_groups(
      {},
      groups({standard_group(arr({rec(1, "2024-06-01T00:00:00", "15.5", "0.0001", ",\"DECAY_DATE\":null")}))}));
  check(!null_decay.element_sets.empty() && !null_decay.element_sets[0].decay_epoch.has_value(), "null decay means no decay");
}

void test_propagator() {
  const auto result = merge_groups(
      {},
      groups({standard_group(arr({
          rec(1, "2024-06-01T00:00:00", "15.5"),
          rec(2, "2024-06-01T00:00:00", "6.4"),
          rec(3, "2024-06-01T00:00:00", "6.41"),
          rec(4, "2024-06-01T00:00:00", "6"),
          rec(5, "2024-06-01T00:00:00", "8"),
          rec(6, "2024-06-01T00:00:00", "15.5", "0.0001", ",\"MEAN_ELEMENT_THEORY\":\"sdp4\""),
          rec(7, "2024-06-01T00:00:00", "2", "0.0001", ",\"MEAN_ELEMENT_THEORY\":\"SGP4\""),
          rec(8, "2024-06-01T00:00:00", "0.99", "0.0001", ",\"MEAN_ELEMENT_THEORY\":\"SGP/SGP4\""),
      }))}));
  check(result.outcome == RefreshOutcome::applied && result.element_sets.size() == 8, "propagator cases parse");
  const ElementSet* leo = find_id(result.element_sets, 1);
  const ElementSet* boundary = find_id(result.element_sets, 2);
  const ElementSet* just_under = find_id(result.element_sets, 3);
  const ElementSet* deep_int = find_id(result.element_sets, 4);
  const ElementSet* near_int = find_id(result.element_sets, 5);
  const ElementSet* labeled_sdp4 = find_id(result.element_sets, 6);
  const ElementSet* labeled_sgp4 = find_id(result.element_sets, 7);
  const ElementSet* labeled_sgp_sgp4 = find_id(result.element_sets, 8);
  check(leo && leo->propagator == Propagator::sgp4, "omitted theory uses sgp4 under 225 minutes");
  check(boundary && boundary->propagator == Propagator::sdp4, "period of 225 minutes is sdp4");
  check(just_under && just_under->propagator == Propagator::sgp4, "period just under 225 minutes is sgp4");
  check(deep_int && deep_int->propagator == Propagator::sdp4, "integer mean motion 6 is sdp4");
  check(near_int && near_int->propagator == Propagator::sgp4, "integer mean motion 8 is sgp4");
  check(labeled_sdp4 && labeled_sdp4->propagator == Propagator::sgp4,
        "SDP4 label does not override a near-earth period");
  check(labeled_sgp4 && labeled_sgp4->propagator == Propagator::sdp4,
        "SGP4 label does not override a deep-space period");
  check(labeled_sgp_sgp4 && labeled_sgp_sgp4->propagator == Propagator::sdp4,
        "SGP/SGP4 label does not override a deep-space period");
}

void test_malformed_json() {
  const std::vector<ElementSet> previous{sample(9, 0.9), sample(4, 0.4), sample(7, 0.7)};
  const auto not_json = merge_groups(previous, groups({standard_group("not json")}));
  check(not_json.outcome == RefreshOutcome::rejected && same_catalog(not_json.element_sets, previous),
        "malformed json rejects and keeps previous");

  const auto object = merge_groups(previous, groups({standard_group("{\"NORAD_CAT_ID\":1}")}));
  check(object.outcome == RefreshOutcome::rejected && same_catalog(object.element_sets, previous),
        "a JSON object is not a group array");

  const auto missing = merge_groups(
      previous,
      groups({standard_group(std::string("[") + rec(1, "2024-06-01T00:00:00", "15.5") + ",{\"NORAD_CAT_ID\":2}]")}));
  check(missing.outcome == RefreshOutcome::rejected && same_catalog(missing.element_sets, previous),
        "a record missing a field fails the group and keeps previous");

  std::string fractional = rec(1, "2024-06-01T00:00:00", "15.5");
  const auto id_key = fractional.find("\"NORAD_CAT_ID\":1");
  check(id_key != std::string::npos, "fixture has an integer catalog number");
  if (id_key != std::string::npos) fractional.replace(id_key, std::string("\"NORAD_CAT_ID\":1").size(), "\"NORAD_CAT_ID\":100000.5");
  const auto fraction = merge_groups(previous, groups({standard_group("[" + fractional + "]")}));
  check(fraction.outcome == RefreshOutcome::rejected && same_catalog(fraction.element_sets, previous),
        "a fractional catalog number fails the group and keeps previous");

  const auto empty_previous = merge_groups({}, groups({standard_group("[")}));
  check(empty_previous.outcome == RefreshOutcome::rejected && empty_previous.element_sets.empty(),
        "malformed json rejects an empty previous");
}

bool write_text(const std::filesystem::path& path, std::string_view contents) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (ec) return false;
  std::ofstream out(path, std::ios::binary);
  if (!out) return false;
  out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
  return static_cast<bool>(out);
}

void test_file_adapter() {
  const auto root = std::filesystem::temp_directory_path() / "conjunction-catalog-refresh";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  std::filesystem::create_directories(root / "standard", ec);
  std::filesystem::create_directories(root / "supplemental", ec);

  const char* pretty = R"([
  {
    "OBJECT_NAME": "TEST \"SAT\"",
    "NORAD_CAT_ID": 100000,
    "EPOCH": "2024-03-15T12:34:56.123456",
    "MEAN_MOTION": 15.5,
    "ECCENTRICITY": 0.001,
    "INCLINATION": 51.6,
    "RA_OF_ASC_NODE": 10,
    "ARG_OF_PERICENTER": 20,
    "MEAN_ANOMALY": 30,
    "BSTAR": 1.2e-4,
    "MEAN_MOTION_DOT": 6.108e-5,
    "MEAN_MOTION_DDOT": 0,
    "DECAY_DATE": "2020-01-02"
  }
])";
  check(write_text(root / "standard" / "b.json", arr({rec(10, "2024-06-01T00:00:00", "15.5", "0.22")})), "writes b.json");
  check(write_text(root / "standard" / "a.json", arr({rec(10, "2024-06-01T00:00:00", "15.5", "0.11")})), "writes a.json");
  check(write_text(root / "standard" / "c.json", pretty), "writes pretty json");
  check(write_text(root / "standard" / "notes.txt", "GROUP=not-a-group"), "writes ignored text");
  check(write_text(root / "supplemental" / "s.json", arr({rec(100000, "2020-01-01T00:00:00", "14", "0.77")})),
        "writes supplemental");

  const auto loaded = load_group_directory(root);
  check(loaded.has_value(), "directory load succeeds");
  if (loaded) {
    check(loaded->size() == 4, "loader reads json files and skips notes.txt");
    const std::vector<ElementSet> previous{sample(2, 0.2), sample(1, 0.1)};
    const auto result = merge_groups(previous, loaded);
    check(result.outcome == RefreshOutcome::applied, "file adapter merge applies");
    check(result.element_sets.size() == 2, "file adapter merges to two catalog numbers");
    const ElementSet* ten = find_id(result.element_sets, 10);
    const ElementSet* high = find_id(result.element_sets, 100000);
    check(ten && ten->bstar == 0.11 && ten->element_set_class == ElementSetClass::standard,
          "lexicographic file order keeps the first equal epoch");
    check(high && high->element_set_class == ElementSetClass::supplemental && high->bstar == 0.77,
          "file supplemental replaces the standard record");
    if (result.element_sets.size() == 2) {
      check(result.element_sets[0].catalog_number.value == 10 && result.element_sets[1].catalog_number.value == 100000,
            "file adapter result is sorted");
    }
  }

  const auto missing = load_group_directory(root / "missing");
  check(!missing.has_value(), "missing root fails the fetch");
  const std::vector<ElementSet> previous{sample(8, 0.8), sample(3, 0.3)};
  const auto missing_result = merge_groups(previous, missing);
  check(missing_result.outcome == RefreshOutcome::rejected && same_catalog(missing_result.element_sets, previous),
        "missing root rejects and keeps previous");

  const auto only_standard = root / "only-standard";
  std::filesystem::create_directories(only_standard / "standard", ec);
  check(write_text(only_standard / "standard" / "a.json", arr({rec(1, "2024-06-01T00:00:00", "15.5")})),
        "writes a standard-only mirror");
  const auto dropped_supplemental = load_group_directory(only_standard);
  check(!dropped_supplemental.has_value(), "a missing supplemental directory fails the fetch");
  const auto dropped_result = merge_groups(previous, dropped_supplemental);
  check(dropped_result.outcome == RefreshOutcome::rejected && same_catalog(dropped_result.element_sets, previous),
        "a missing supplemental directory keeps previous");

  const auto empty_root = root / "empty";
  std::filesystem::create_directories(empty_root / "standard", ec);
  std::filesystem::create_directories(empty_root / "supplemental", ec);
  const auto empty_loaded = load_group_directory(empty_root);
  check(empty_loaded.has_value() && empty_loaded->empty(), "empty class directories are a successful fetch");
  const auto empty_result = merge_groups({}, empty_loaded);
  check(empty_result.outcome == RefreshOutcome::applied && empty_result.element_sets.empty(),
        "empty class directories apply to an empty previous");

  check(write_text(root / "standard" / "bad.json", "{not an array"), "writes malformed file");
  const auto bad = load_group_directory(root);
  check(!bad.has_value(), "a file that is not a JSON array fails the fetch");
  const auto bad_result = merge_groups(previous, bad);
  check(bad_result.outcome == RefreshOutcome::rejected && same_catalog(bad_result.element_sets, previous),
        "malformed file rejects through the shared merge");

  std::filesystem::remove(root / "standard" / "bad.json", ec);
  const auto locked = root / "standard" / "locked.json";
  check(write_text(locked, arr({rec(1, "2024-06-01T00:00:00", "15.5")})), "writes locked file");
  std::filesystem::permissions(locked, std::filesystem::perms::none, std::filesystem::perm_options::replace, ec);
  std::ifstream probe(locked);
  if (!probe) {
    const auto unreadable = load_group_directory(root);
    check(!unreadable.has_value(), "unreadable file fails the fetch");
  }
  std::filesystem::permissions(
      locked,
      std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
      std::filesystem::perm_options::replace,
      ec);
  std::filesystem::remove_all(root, ec);
}

void test_href_discovery() {
  const char* html =
      "<p>Mention GROUP=not-a-group and FILE=not-a-file in text.</p>"
      "<a href=\"gp.php?GROUP=last-30-days&FORMAT=csv\">a</a>"
      "<a href=\"table.php?GROUP=last-30-days&FORMAT=csv\">b</a>"
      "<a href=\"gp.php?GROUP=stations&amp;FORMAT=csv\">c</a>"
      "<a href=gp.php?GROUP=active&FORMAT=csv>d</a>"
      "<a href=\"gp.php?SPECIAL=gpz&FORMAT=csv\">e</a>"
      "<A HREF='sup-gp.php?FILE=starlink&FORMAT=csv'>f</A>"
      "<a href=\"sup-gp.php?FILE=starlink&FORMAT=tle\">g</a>"
      "<a href=\"sup-gp.php?FILE=oneweb&FORMAT=csv\">h</a>";
  const auto groups = query_values_in_hrefs(html, "GROUP");
  check(groups.size() == 3 && groups[0] == "last-30-days" && groups[1] == "stations" && groups[2] == "active",
        "GROUP= values come from hrefs, deduped, in order");
  const auto files = query_values_in_hrefs(html, "FILE");
  check(files.size() == 2 && files[0] == "starlink" && files[1] == "oneweb",
        "FILE= values come from hrefs, deduped, in order");
}

}

int main() {
  test_accept_merge();
  test_ninety_percent();
  test_empty_previous_and_failed_fetch();
  test_supplemental_replaces_older();
  test_latest_epoch_and_equal_epoch();
  test_catalog_number_and_epoch_truncation();
  test_decay_date();
  test_propagator();
  test_malformed_json();
  test_file_adapter();
  test_href_discovery();
  return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
