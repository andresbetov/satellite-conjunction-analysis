#include "conjunction/reference/due.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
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
using conjunction::CloseApproach;
using conjunction::EphemerisSample;
using conjunction::ReferenceEphemeris;
using conjunction::UtcTime;
using conjunction::reference::DueRequest;
using conjunction::reference::due;
using conjunction::reference::load_vectors_file;
using conjunction::reference::parse_vectors;

using namespace std::chrono;

UtcTime at(int year_n, unsigned month_n, unsigned day_n, int hour, int minute, int second, int millis = 0) {
  const year_month_day ymd{year{year_n}, month{month_n}, day{day_n}};
  return UtcTime{sys_days{ymd} + hours{hour} + minutes{minute} + seconds{second} + milliseconds{millis}};
}

ReferenceEphemeris make_table(CatalogNumber primary, std::vector<UtcTime> times) {
  ReferenceEphemeris table;
  table.primary = primary;
  for (UtcTime time : times) {
    EphemerisSample sample;
    sample.time = time;
    table.samples.push_back(sample);
  }
  return table;
}

CloseApproach make_ca(CatalogNumber primary, UtcTime tca) {
  CloseApproach approach;
  approach.primary = primary;
  approach.tca = tca;
  return approach;
}

bool same_window(const DueRequest& request, CatalogNumber primary, UtcTime now) {
  return request.primary == primary && request.start.instant == now.instant &&
         request.stop.instant == (now.instant + days{7});
}

bool same_sample(
    const EphemerisSample& sample,
    UtcTime time,
    double x,
    double y,
    double z,
    double vx,
    double vy,
    double vz) {
  return sample.time.instant == time.instant && sample.position_km.x == x && sample.position_km.y == y &&
         sample.position_km.z == z && sample.velocity_km_s.x == vx && sample.velocity_km_s.y == vy &&
         sample.velocity_km_s.z == vz;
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

void test_due_order() {
  const UtcTime now = at(2026, 1, 1, 0, 0, 0);
  const CatalogNumber a{1};
  const CatalogNumber b{2};
  const CatalogNumber c{3};
  const CatalogNumber d{4};
  const CatalogNumber e{5};
  const CatalogNumber f{6};
  const CatalogNumber g{7};
  const CatalogNumber h{8};

  const UtcTime a_request{now.instant - hours{1}};
  const UtcTime c_request{now.instant - hours{13}};
  const UtcTime e_request{now.instant - hours{20}};
  const UtcTime fresh{now.instant - hours{1}};

  const CatalogNumber primaries[] = {a, b, c, d, e, f, g};
  const CloseApproach approaches[] = {
      make_ca(a, UtcTime{a_request.instant - milliseconds{1}}),
      make_ca(b, now),
      make_ca(c, c_request),
      make_ca(g, now),
      make_ca(h, now),
  };
  const ReferenceEphemeris tables[] = {
      make_table(a, {a_request, UtcTime{a_request.instant + days{1}}}),
      make_table(c, {c_request, UtcTime{c_request.instant + days{2}}}),
      make_table(e, {e_request}),
      make_table(f, {fresh}),
      make_table(g, {fresh, UtcTime{fresh.instant + days{1}}}),
  };

  const auto got = due(primaries, approaches, tables, now);
  check(got.size() == 5, "B A C D E are due and F G are not");
  if (got.size() == 5) {
    const CatalogNumber order[] = {b, a, c, d, e};
    bool matches = true;
    for (std::size_t i = 0; i < 5; ++i) {
      if (!same_window(got[i], order[i], now)) matches = false;
    }
    check(matches, "due order is B, A, C, D, E from now through now plus seven days");
    check(got[0].stop.instant == at(2026, 1, 8, 0, 0, 0).instant, "stop is 2026-01-08T00:00:00Z");
  }
}

void test_due_age_and_coverage() {
  const UtcTime now = at(2026, 1, 1, 0, 0, 0);
  const CatalogNumber primary{11};

  const UtcTime exact{now.instant - hours{12}};
  const auto exact_due = due(
      std::vector<CatalogNumber>{primary},
      std::vector<CloseApproach>{make_ca(primary, exact)},
      std::vector<ReferenceEphemeris>{make_table(primary, {exact, UtcTime{exact.instant + hours{1}}})},
      now);
  check(exact_due.empty(), "age exactly 12h and covered is absent");

  const UtcTime just_over{now.instant - hours{12} - milliseconds{1}};
  const auto over_due = due(
      std::vector<CatalogNumber>{primary},
      std::vector<CloseApproach>{make_ca(primary, just_over)},
      std::vector<ReferenceEphemeris>{make_table(primary, {just_over, UtcTime{just_over.instant + hours{1}}})},
      now);
  check(over_due.size() == 1 && same_window(over_due[0], primary, now), "age 12h plus 1ms is present");

  const UtcTime begin{now.instant - minutes{1}};
  const UtcTime end{begin.instant + hours{2}};
  const auto endpoints = due(
      std::vector<CatalogNumber>{primary},
      std::vector<CloseApproach>{make_ca(primary, begin), make_ca(primary, end)},
      std::vector<ReferenceEphemeris>{make_table(primary, {begin, end})},
      now);
  check(endpoints.empty(), "a TCA on the first sample and on the last sample is covered");

  const CatalogNumber before_id{12};
  const CatalogNumber after_id{13};
  const CatalogNumber outside[] = {before_id, after_id};
  const CloseApproach outside_approaches[] = {
      make_ca(before_id, UtcTime{begin.instant - milliseconds{1}}),
      make_ca(after_id, UtcTime{end.instant + milliseconds{1}}),
  };
  const ReferenceEphemeris outside_tables[] = {
      make_table(before_id, {begin, end}),
      make_table(after_id, {begin, end}),
  };
  const auto uncovered = due(outside, outside_approaches, outside_tables, now);
  check(uncovered.size() == 2 && same_window(uncovered[0], before_id, now) && same_window(uncovered[1], after_id, now),
        "a TCA 1ms outside either end is due when the table is one minute old");

  const UtcTime slide_begin{now.instant - hours{1}};
  const UtcTime slide_end{slide_begin.instant + days{7}};
  const ReferenceEphemeris slide = make_table(primary, {slide_begin, slide_end});
  const auto no_approach = due(
      std::vector<CatalogNumber>{primary},
      std::vector<CloseApproach>{},
      std::vector<ReferenceEphemeris>{slide},
      now);
  check(no_approach.empty(), "a one-hour-old table with no close approach is not due when the window has slid");

  const auto still_inside = due(
      std::vector<CatalogNumber>{primary},
      std::vector<CloseApproach>{make_ca(primary, now)},
      std::vector<ReferenceEphemeris>{slide},
      now);
  check(still_inside.empty(), "a close approach still inside a slid table is not due");

  const auto past_end = due(
      std::vector<CatalogNumber>{primary},
      std::vector<CloseApproach>{make_ca(primary, UtcTime{slide_end.instant + milliseconds{1}})},
      std::vector<ReferenceEphemeris>{slide},
      now);
  check(past_end.size() == 1 && same_window(past_end[0], primary, now),
        "a close approach past the last sample of a slid table is due");
}

void test_due_selection_and_sort() {
  const UtcTime now = at(2026, 4, 2, 3, 4, 5, 123);
  const CatalogNumber primary{21};
  const CatalogNumber other{22};
  const UtcTime fresh{now.instant - minutes{1}};
  const ReferenceEphemeris short_table = make_table(primary, {fresh});
  const ReferenceEphemeris cover = make_table(primary, {fresh, UtcTime{now.instant + days{2}}});
  const auto second_covers = due(
      std::vector<CatalogNumber>{primary},
      std::vector<CloseApproach>{make_ca(primary, UtcTime{now.instant + hours{1}})},
      std::vector<ReferenceEphemeris>{short_table, cover},
      now);
  check(second_covers.size() == 1 && same_window(second_covers[0], primary, now),
        "a later table that covers does not cancel a short first table");

  ReferenceEphemeris empty_first;
  empty_first.primary = primary;
  const auto empty_then_cover = due(
      std::vector<CatalogNumber>{primary},
      std::vector<CloseApproach>{make_ca(primary, now)},
      std::vector<ReferenceEphemeris>{empty_first, cover},
      now);
  check(empty_then_cover.size() == 1, "a later table that covers does not cancel an empty first table");

  const ReferenceEphemeris fresh_cover = make_table(primary, {fresh, UtcTime{now.instant + days{1}}});
  const auto ignored = due(
      std::vector<CatalogNumber>{primary},
      std::vector<CloseApproach>{make_ca(other, UtcTime{now.instant + days{3}})},
      std::vector<ReferenceEphemeris>{fresh_cover},
      now);
  check(ignored.empty(), "a close approach of another primary does not count");

  const CatalogNumber dup[] = {primary, primary};
  const auto once = due(dup, std::vector<CloseApproach>{}, std::vector<ReferenceEphemeris>{}, now);
  check(once.size() == 1 && same_window(once[0], primary, now), "a duplicate primary produces one request");
  if (once.size() == 1) {
    check(once[0].start.instant == now.instant, "start keeps the millisecond clock");
    check(once[0].stop.instant - once[0].start.instant == days{7}, "stop is seven days later on that clock");
  }

  const auto none = due(
      std::vector<CatalogNumber>{},
      std::vector<CloseApproach>{make_ca(primary, now)},
      std::vector<ReferenceEphemeris>{},
      now);
  check(none.empty(), "an empty primary span produces an empty vector");

  const CatalogNumber first{31};
  const CatalogNumber second{32};
  const UtcTime shared{now.instant - hours{20}};
  const CatalogNumber same_time[] = {first, second};
  const ReferenceEphemeris same_tables[] = {make_table(first, {shared}), make_table(second, {shared})};
  const auto kept = due(same_time, std::vector<CloseApproach>{}, same_tables, now);
  check(kept.size() == 2 && same_window(kept[0], first, now) && same_window(kept[1], second, now),
        "two band-2 primaries with the same request time keep primary-list order");

  const UtcTime earlier{now.instant - hours{30}};
  const UtcTime later{now.instant - hours{13}};
  const CatalogNumber age_order[] = {first, second};
  const ReferenceEphemeris age_tables[] = {make_table(first, {later}), make_table(second, {earlier})};
  const auto aged = due(age_order, std::vector<CloseApproach>{}, age_tables, now);
  check(aged.size() == 2 && aged[0].primary == second && aged[1].primary == first,
        "an earlier request time sorts before a later one in the same band");

  const CatalogNumber missing_order[] = {first, second};
  ReferenceEphemeris empty_samples;
  empty_samples.primary = first;
  const ReferenceEphemeris missing_tables[] = {empty_samples};
  const auto missing_first = due(missing_order, std::vector<CloseApproach>{}, missing_tables, now);
  check(missing_first.size() == 2 && missing_first[0].primary == first && missing_first[1].primary == second,
        "an empty sample list is missing and does not sort after a primary with no table");

  ReferenceEphemeris backwards;
  backwards.primary = primary;
  EphemerisSample late;
  late.time = UtcTime{now.instant + hours{1}};
  EphemerisSample early;
  early.time = fresh;
  backwards.samples.push_back(late);
  backwards.samples.push_back(early);
  const auto span = due(
      std::vector<CatalogNumber>{primary},
      std::vector<CloseApproach>{make_ca(primary, fresh)},
      std::vector<ReferenceEphemeris>{backwards},
      now);
  check(span.empty(), "coverage uses the earliest and latest samples, not vector order");
}

void test_file_adapter() {
  const auto root = std::filesystem::temp_directory_path() / "conjunction-reference-vectors";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  std::filesystem::create_directories(root, ec);

  const char* minimal =
      "Start time      : A.D. 2026-Dec-25 00:00:00.0000 UT\n"
      "Reference frame : ICRF\n"
      "Output units    : KM-S\n"
      "$$SOE\n"
      "\n"
      "2461399.500000000, A.D. 2026-Dec-25 00:00:00.0000, 1.25E+03, -2.5, 3.25, 0.125, -0.5, 4, 99,\n"
      "2461400.500000000, A.D. 2026-Dec-26 12:30:45.2500, 8, 9, 10, 11, 12, 13,\n"
      "$$EOE\n";
  const char* reversed =
      "$$SOE\n"
      "2461400.500000000, A.D. 2026-Dec-26 12:30:45.2500, 8, 9, 10, 11, 12, 13,\n"
      "2461399.500000000, A.D. 2026-Dec-25 00:00:00.0000, 1250, -2.5, 3.25, 0.125, -0.5, 4,\n"
      "$$EOE\n";
  const char* tdb =
      "Calendar Date (TDB)\n"
      "$$SOE\n"
      "2461100.000000000, A.D. 2026-Jun-01 00:00:00.0000, 1, 2, 3, 4, 5, 6,\n"
      "$$EOE\n";
  const char* ecliptic =
      "Reference frame : Ecliptic of J2000.0\n"
      "$$SOE\n"
      "2461399.500000000, A.D. 2026-Dec-25 00:00:00.0000, 1, 2, 3, 4, 5, 6,\n"
      "$$EOE\n";
  const char* units =
      "Output units    : AU-D\n"
      "$$SOE\n"
      "2461399.500000000, A.D. 2026-Dec-25 00:00:00.0000, 1, 2, 3, 4, 5, 6,\n"
      "$$EOE\n";
  const char* no_soe =
      "2461399.500000000, A.D. 2026-Dec-25 00:00:00.0000, 1, 2, 3, 4, 5, 6,\n"
      "$$EOE\n";

  const auto minimal_path = root / "minimal.txt";
  const auto reversed_path = root / "reversed.txt";
  check(write_text(minimal_path, minimal), "writes the UT fixture");
  check(write_text(reversed_path, reversed), "writes the reversed fixture");
  check(write_text(root / "tdb.txt", tdb), "writes the TDB fixture");
  check(write_text(root / "ecliptic.txt", ecliptic), "writes the ecliptic fixture");
  check(write_text(root / "units.txt", units), "writes the units fixture");
  check(write_text(root / "no-soe.txt", no_soe), "writes the marker fixture");

  const CatalogNumber primary{25544};
  const auto loaded = load_vectors_file(primary, minimal_path);
  check(loaded.has_value(), "a UT CSV fixture loads");
  if (loaded) {
    check(loaded->primary == primary, "the loaded primary is the argument, not a field in the body");
    check(loaded->samples.size() == 2, "both samples load");
    if (loaded->samples.size() == 2) {
      check(same_sample(loaded->samples[0], at(2026, 12, 25, 0, 0, 0), 1250, -2.5, 3.25, 0.125, -0.5, 4),
            "the first sample keeps its UTC time, position, and velocity");
      check(same_sample(loaded->samples[1], at(2026, 12, 26, 12, 30, 45, 250), 8, 9, 10, 11, 12, 13),
            "the second sample keeps its UTC time, position, and velocity");
    }
  }

  const auto sorted = load_vectors_file(CatalogNumber{7}, reversed_path);
  check(sorted.has_value(), "a fixture with neither frame nor units loads");
  if (sorted) {
    check(sorted->primary == CatalogNumber{7}, "reverse-file load stamps its own primary");
    check(sorted->samples.size() == 2, "reversed rows still load both samples");
    if (sorted->samples.size() == 2) {
      check(sorted->samples[0].time.instant == at(2026, 12, 25, 0, 0, 0).instant &&
                sorted->samples[1].time.instant == at(2026, 12, 26, 12, 30, 45, 250).instant,
            "rows in reverse file order come back time-sorted");
    }
  }

  const auto converted = load_vectors_file(primary, root / "tdb.txt");
  check(converted.has_value() && converted->samples.size() == 1, "a TDB table loads one sample");
  if (converted && converted->samples.size() == 1) {
    check(converted->samples[0].time.instant == at(2026, 5, 31, 23, 58, 50, 816).instant,
          "TDB 2026-Jun-01 00:00:00.0000 converts to 2026-May-31 23:58:50.816");
    check(same_sample(converted->samples[0], at(2026, 5, 31, 23, 58, 50, 816), 1, 2, 3, 4, 5, 6),
          "TDB conversion keeps position and velocity");
  }

  check(!load_vectors_file(primary, root / "ecliptic.txt"), "a Reference frame of Ecliptic of J2000.0 returns nullopt");
  check(!load_vectors_file(primary, root / "units.txt"), "an Output units line of AU-D returns nullopt");
  check(!load_vectors_file(primary, root / "missing.txt"), "a missing file returns nullopt");
  check(!load_vectors_file(primary, root), "a directory returns nullopt");
  check(!load_vectors_file(primary, root / "no-soe.txt"), "a body with no $$SOE returns nullopt");

  const auto locked = root / "locked.txt";
  check(write_text(locked, minimal), "writes the locked fixture");
  std::filesystem::permissions(locked, std::filesystem::perms::none, std::filesystem::perm_options::replace, ec);
  std::ifstream probe(locked);
  if (!probe) {
    check(!load_vectors_file(primary, locked), "an unreadable file returns nullopt");
  }
  probe.close();
  std::filesystem::permissions(
      locked,
      std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
      std::filesystem::perm_options::replace,
      ec);
  std::filesystem::remove_all(root, ec);
}

void test_parse_edges() {
  const CatalogNumber primary{3};
  const char* tt =
      "Calendar Date (TT)\n"
      "$$SOE\n"
      "2461100.000000000, A.D. 2026-Jun-01 00:00:00.0000, 1, 2, 3, 4, 5, 6,\n"
      "$$EOE\n";
  const auto tt_table = parse_vectors(primary, tt);
  check(tt_table && tt_table->samples.size() == 1 &&
            tt_table->samples[0].time.instant == at(2026, 5, 31, 23, 58, 50, 816).instant,
        "a TT header converts by the same offset as TDB");

  const char* start_tdb =
      "Start time      : A.D. 2026-Jun-01 00:00:00.0000 TDB\n"
      "$$SOE\n"
      "2461100.000000000, A.D. 2026-Jun-01 00:00:00.0000, 1, 2, 3, 4, 5, 6,\n"
      "$$EOE\n";
  const auto start = parse_vectors(primary, start_tdb);
  check(start && start->samples.size() == 1 &&
            start->samples[0].time.instant == at(2026, 5, 31, 23, 58, 50, 816).instant,
        "a Start time labeled TDB converts to UTC");

  const char* ut_tilde =
      "Calendar Date (UT~)\n"
      "$$SOE\n"
      "2461100.000000000, A.D. 2026-Jun-01 00:00:00.0000, 1, 2, 3, 4, 5, 6,\n"
      "$$EOE\n";
  const auto labeled_ut = parse_vectors(primary, ut_tilde);
  check(labeled_ut && labeled_ut->samples.size() == 1 &&
            labeled_ut->samples[0].time.instant == at(2026, 6, 1, 0, 0, 0).instant,
        "Calendar Date (UT~ stays on the printed UTC instant");

  const char* early =
      "Calendar Date (TDB)\n"
      "$$SOE\n"
      "2441317.500000000, A.D. 1971-Dec-31 00:00:00.0000, 1, 2, 3, 4, 5, 6,\n"
      "$$EOE\n";
  check(!parse_vectors(primary, early), "a TDB tag before 1972-01-01 returns nullopt");

  const char* ut_early =
      "$$SOE\n"
      "2441317.500000000, A.D. 1971-Jun-01 00:00:00.0000, 1, 2, 3, 4, 5, 6,\n"
      "$$EOE\n";
  const auto ut_old = parse_vectors(primary, ut_early);
  check(ut_old && ut_old->samples.size() == 1 && ut_old->samples[0].time.instant == at(1971, 6, 1, 0, 0, 0).instant,
        "an unlabeled instant before 1972 stays on its printed UTC time");

  const char* round_down =
      "$$SOE\n"
      "2461100.000000000, A.D. 2026-Jun-01 00:00:00.0004, 1, 2, 3, 4, 5, 6,\n"
      "$$EOE\n";
  const char* round_up =
      "$$SOE\n"
      "2461100.000000000, A.D. 2026-Jun-01 00:00:00.0006, 1, 2, 3, 4, 5, 6,\n"
      "$$EOE\n";
  const char* carry =
      "$$SOE\n"
      "2461100.000000000, A.D. 2026-Jun-01 23:59:59.9996, 1, 2, 3, 4, 5, 6,\n"
      "$$EOE\n";
  const auto down = parse_vectors(primary, round_down);
  const auto up = parse_vectors(primary, round_up);
  const auto next = parse_vectors(primary, carry);
  check(down && down->samples.size() == 1 && down->samples[0].time.instant == at(2026, 6, 1, 0, 0, 0, 0).instant,
        "0.0004 seconds rounds to the earlier millisecond");
  check(up && up->samples.size() == 1 && up->samples[0].time.instant == at(2026, 6, 1, 0, 0, 0, 1).instant,
        "0.0006 seconds rounds to the next millisecond");
  check(next && next->samples.size() == 1 && next->samples[0].time.instant == at(2026, 6, 2, 0, 0, 0, 0).instant,
        "a rounded millisecond carries into the next day");

  const char* bad =
      "$$SOE\n"
      "2461100.000000000, A.D. 2026-Jun-01 00:00:00.0000, 1, 2, 3, 4, 5, 6,\n"
      "not a row\n"
      "$$EOE\n";
  check(!parse_vectors(primary, bad), "a row that does not parse fails the whole body");

  const char* non_finite =
      "$$SOE\n"
      "2461100.000000000, A.D. 2026-Jun-01 00:00:00.0000, 1, 2, nan, 4, 5, 6,\n"
      "$$EOE\n";
  check(!parse_vectors(primary, non_finite), "a non-finite component fails the whole body");

  const char* empty =
      "$$SOE\n"
      "$$EOE\n";
  check(!parse_vectors(primary, empty), "no rows returns nullopt");
  check(!parse_vectors(primary, "$$SOE\n"), "a missing $$EOE returns nullopt");
}

}

int main() {
  test_due_order();
  test_due_age_and_coverage();
  test_due_selection_and_sort();
  test_file_adapter();
  test_parse_edges();
  return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
