#include "conjunction/reference/due.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

extern "C" std::size_t conjunction_reference_curl_write(
    char* ptr, std::size_t size, std::size_t nmemb, void* userdata) {
  auto* body = static_cast<std::string*>(userdata);
  const std::size_t nbytes = size * nmemb;
  body->append(ptr, nbytes);
  return nbytes;
}

std::string_view trim(std::string_view text) {
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0) text.remove_prefix(1);
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0) text.remove_suffix(1);
  return text;
}

std::vector<std::string_view> split_lines(std::string_view body) {
  std::vector<std::string_view> lines;
  std::size_t i = 0;
  while (i < body.size()) {
    const auto end = body.find('\n', i);
    const auto stop = end == std::string_view::npos ? body.size() : end;
    auto line = body.substr(i, stop - i);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    lines.push_back(line);
    if (end == std::string_view::npos) break;
    i = end + 1;
  }
  return lines;
}

bool frame_and_units_ok(const std::vector<std::string_view>& lines) {
  for (const std::string_view line : lines) {
    if (line.find("Reference frame") != std::string_view::npos && line.find("ICRF") == std::string_view::npos) {
      return false;
    }
    if (line.find("Output units") != std::string_view::npos && line.find("KM-S") == std::string_view::npos) {
      return false;
    }
  }
  return true;
}

struct Markers {
  std::size_t soe{0};
  std::size_t eoe{0};
};

std::optional<Markers> find_markers(const std::vector<std::string_view>& lines) {
  std::optional<std::size_t> soe;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    const auto line = trim(lines[i]);
    if (!soe && line == "$$SOE") {
      soe = i;
      continue;
    }
    if (soe && line == "$$EOE") return Markers{*soe, i};
  }
  return std::nullopt;
}

enum class TimeScale { utc, terrestrial };

std::optional<TimeScale> start_time_scale(std::string_view line) {
  constexpr std::string_view k_label = "Start time";
  const auto pos = line.find(k_label);
  if (pos == std::string_view::npos) return std::nullopt;
  const std::string_view rest = line.substr(pos + k_label.size());
  std::optional<TimeScale> scale;
  for (std::size_t i = 0; i < rest.size();) {
    if (std::isalpha(static_cast<unsigned char>(rest[i])) == 0) {
      ++i;
      continue;
    }
    std::size_t j = i + 1;
    while (j < rest.size() && std::isalpha(static_cast<unsigned char>(rest[j])) != 0) ++j;
    const auto token = rest.substr(i, j - i);
    if (token == "UT") scale = TimeScale::utc;
    else if (token == "TDB" || token == "TT") scale = TimeScale::terrestrial;
    if (j < rest.size() && rest[j] == '~') ++j;
    i = j;
  }
  return scale;
}

TimeScale timescale_before(const std::vector<std::string_view>& lines, std::size_t soe) {
  bool calendar_tt = false;
  bool calendar_ut = false;
  bool start_tt = false;
  for (std::size_t i = 0; i < soe; ++i) {
    const std::string_view line = lines[i];
    if (line.find("Calendar Date (TDB") != std::string_view::npos ||
        line.find("Calendar Date (TT") != std::string_view::npos) {
      calendar_tt = true;
    } else if (line.find("Calendar Date (UT") != std::string_view::npos) {
      calendar_ut = true;
    }
    if (const auto labeled = start_time_scale(line)) {
      if (*labeled == TimeScale::terrestrial) start_tt = true;
    }
  }
  if (calendar_tt) return TimeScale::terrestrial;
  if (calendar_ut) return TimeScale::utc;
  if (start_tt) return TimeScale::terrestrial;
  return TimeScale::utc;
}

struct Leap {
  int year;
  unsigned month;
  unsigned day;
  int tai_minus_utc;
};

constexpr Leap k_leaps[] = {
    {1972, 1, 1, 10}, {1972, 7, 1, 11}, {1973, 1, 1, 12}, {1974, 1, 1, 13}, {1975, 1, 1, 14},
    {1976, 1, 1, 15}, {1977, 1, 1, 16}, {1978, 1, 1, 17}, {1979, 1, 1, 18}, {1980, 1, 1, 19},
    {1981, 7, 1, 20}, {1982, 7, 1, 21}, {1983, 7, 1, 22}, {1985, 7, 1, 23}, {1988, 1, 1, 24},
    {1990, 1, 1, 25}, {1991, 1, 1, 26}, {1992, 7, 1, 27}, {1993, 7, 1, 28}, {1994, 7, 1, 29},
    {1996, 1, 1, 30}, {1997, 7, 1, 31}, {1999, 1, 1, 32}, {2006, 1, 1, 33}, {2009, 1, 1, 34},
    {2012, 7, 1, 35}, {2015, 7, 1, 36}, {2017, 1, 1, 37},
};

std::chrono::sys_days midnight(int year, unsigned month, unsigned day) {
  return std::chrono::sys_days{
      std::chrono::year_month_day{std::chrono::year{year}, std::chrono::month{month}, std::chrono::day{day}}};
}

std::optional<int> tai_minus_utc(conjunction::UtcTime utc) {
  std::optional<int> offset;
  for (const Leap& leap : k_leaps) {
    if (utc.instant >= midnight(leap.year, leap.month, leap.day)) offset = leap.tai_minus_utc;
  }
  return offset;
}

// TT - UTC = 32.184s + (TAI - UTC). The TDB-TT periodic term is ignored.
// Two iterations start from 69.184s so the leap table is read at a UTC instant.
std::optional<conjunction::UtcTime> terrestrial_to_utc(conjunction::UtcTime tagged) {
  const auto epoch = midnight(1972, 1, 1);
  if (tagged.instant < epoch) return std::nullopt;
  constexpr std::chrono::milliseconds k_tt_minus_tai{32184};
  auto offset = std::chrono::milliseconds{69184};
  for (int pass = 0; pass < 2; ++pass) {
    const auto leaps = tai_minus_utc(conjunction::UtcTime{tagged.instant - offset});
    if (!leaps) return std::nullopt;
    offset = k_tt_minus_tai + std::chrono::milliseconds{*leaps * 1000};
  }
  return conjunction::UtcTime{tagged.instant - offset};
}

int month_number(std::string_view name) {
  static constexpr std::string_view k_months[] = {
      "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  for (int i = 0; i < 12; ++i) {
    if (k_months[i] == name) return i + 1;
  }
  return 0;
}

bool take(std::string_view text, std::size_t& i, char expected) {
  if (i >= text.size() || text[i] != expected) return false;
  ++i;
  return true;
}

bool take_int(std::string_view text, std::size_t& i, int min_digits, int max_digits, int& out) {
  if (i >= text.size() || std::isdigit(static_cast<unsigned char>(text[i])) == 0) return false;
  int digits = 0;
  int value = 0;
  while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i])) != 0 && digits < max_digits) {
    value = value * 10 + (text[i] - '0');
    ++i;
    ++digits;
  }
  if (digits < min_digits) return false;
  if (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i])) != 0) return false;
  out = value;
  return true;
}

void skip_spaces(std::string_view text, std::size_t& i) {
  while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i])) != 0) ++i;
}

std::optional<conjunction::UtcTime> parse_calendar(std::string_view text) {
  text = trim(text);
  if (text.starts_with("A.D.")) {
    text.remove_prefix(4);
    text = trim(text);
  } else if (!text.empty() && std::isalpha(static_cast<unsigned char>(text.front())) != 0) {
    return std::nullopt;
  }

  std::size_t i = 0;
  int year = 0;
  int day = 0;
  int hour = 0;
  int minute = 0;
  int second = 0;
  if (!take_int(text, i, 1, 6, year) || !take(text, i, '-')) return std::nullopt;
  if (i + 3 > text.size()) return std::nullopt;
  const int month = month_number(text.substr(i, 3));
  if (month == 0) return std::nullopt;
  i += 3;
  if (!take(text, i, '-') || !take_int(text, i, 1, 2, day)) return std::nullopt;
  const std::size_t before_time = i;
  skip_spaces(text, i);
  if (i == before_time) return std::nullopt;
  if (!take_int(text, i, 2, 2, hour) || !take(text, i, ':') || !take_int(text, i, 2, 2, minute) ||
      !take(text, i, ':') || !take_int(text, i, 2, 2, second)) {
    return std::nullopt;
  }
  if (hour > 23 || minute > 59 || second > 59) return std::nullopt;

  int millis = 0;
  if (i < text.size() && text[i] == '.') {
    ++i;
    int digits = 0;
    int round_digit = 0;
    bool saw_round = false;
    bool saw_digit = false;
    while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i])) != 0) {
      const int digit = text[i] - '0';
      saw_digit = true;
      if (digits < 3) millis = millis * 10 + digit;
      else if (digits == 3) {
        round_digit = digit;
        saw_round = true;
      }
      ++digits;
      ++i;
    }
    if (!saw_digit) return std::nullopt;
    while (digits < 3) {
      millis *= 10;
      ++digits;
    }
    if (saw_round && round_digit >= 5) ++millis;
  }
  skip_spaces(text, i);
  if (i != text.size()) return std::nullopt;

  const std::chrono::year_month_day ymd{
      std::chrono::year{year},
      std::chrono::month{static_cast<unsigned>(month)},
      std::chrono::day{static_cast<unsigned>(day)}};
  if (!ymd.ok()) return std::nullopt;
  const auto instant = std::chrono::sys_days{ymd} + std::chrono::hours{hour} + std::chrono::minutes{minute} +
                       std::chrono::seconds{second} + std::chrono::milliseconds{millis};
  return conjunction::UtcTime{instant};
}

std::optional<double> parse_finite(std::string_view raw) {
  if (raw.empty()) return std::nullopt;
  double value = 0;
  const auto parsed = std::from_chars(raw.data(), raw.data() + raw.size(), value);
  if (parsed.ec != std::errc{} || parsed.ptr != raw.data() + raw.size() || !std::isfinite(value)) return std::nullopt;
  return value;
}

std::vector<std::string_view> split_csv(std::string_view line) {
  std::vector<std::string_view> fields;
  std::size_t start = 0;
  for (std::size_t i = 0; i <= line.size(); ++i) {
    if (i == line.size() || line[i] == ',') {
      fields.push_back(trim(line.substr(start, i - start)));
      start = i + 1;
    }
  }
  return fields;
}

std::optional<conjunction::EphemerisSample> parse_sample(std::string_view line, TimeScale scale) {
  const auto fields = split_csv(line);
  if (fields.size() < 8) return std::nullopt;
  if (!parse_finite(fields[0])) return std::nullopt;
  auto tagged = parse_calendar(fields[1]);
  if (!tagged) return std::nullopt;
  if (scale == TimeScale::terrestrial) {
    tagged = terrestrial_to_utc(*tagged);
    if (!tagged) return std::nullopt;
  }
  double component[6] = {};
  for (int i = 0; i < 6; ++i) {
    const auto value = parse_finite(fields[static_cast<std::size_t>(i + 2)]);
    if (!value) return std::nullopt;
    component[i] = *value;
  }
  conjunction::EphemerisSample sample;
  sample.time = *tagged;
  sample.position_km = conjunction::Vec3{component[0], component[1], component[2]};
  sample.velocity_km_s = conjunction::Vec3{component[3], component[4], component[5]};
  return sample;
}

void skip_ws(std::string_view in, std::size_t& i) {
  while (i < in.size() && std::isspace(static_cast<unsigned char>(in[i])) != 0) ++i;
}

bool eat(std::string_view in, std::size_t& i, char expected) {
  if (i >= in.size() || in[i] != expected) return false;
  ++i;
  return true;
}

int hex_nibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::optional<std::uint32_t> read_hex4(std::string_view in, std::size_t& i) {
  if (i + 4 > in.size()) return std::nullopt;
  std::uint32_t value = 0;
  for (int k = 0; k < 4; ++k) {
    const int nibble = hex_nibble(in[i + static_cast<std::size_t>(k)]);
    if (nibble < 0) return std::nullopt;
    value = (value << 4) | static_cast<std::uint32_t>(nibble);
  }
  i += 4;
  return value;
}

void append_utf8(std::string& out, std::uint32_t cp) {
  if (cp <= 0x7F) {
    out.push_back(static_cast<char>(cp));
  } else if (cp <= 0x7FF) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp <= 0xFFFF) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

std::optional<std::string> parse_json_string(std::string_view in, std::size_t& i) {
  if (!eat(in, i, '"')) return std::nullopt;
  std::string out;
  while (i < in.size()) {
    const unsigned char c = static_cast<unsigned char>(in[i]);
    if (c == '"') {
      ++i;
      return out;
    }
    if (c == '\\') {
      ++i;
      if (i >= in.size()) return std::nullopt;
      const char esc = in[i++];
      switch (esc) {
        case '"':
        case '\\':
        case '/':
          out.push_back(esc);
          break;
        case 'b':
          out.push_back('\b');
          break;
        case 'f':
          out.push_back('\f');
          break;
        case 'n':
          out.push_back('\n');
          break;
        case 'r':
          out.push_back('\r');
          break;
        case 't':
          out.push_back('\t');
          break;
        case 'u': {
          auto cp = read_hex4(in, i);
          if (!cp) return std::nullopt;
          if (*cp >= 0xD800 && *cp <= 0xDBFF) {
            if (i + 1 >= in.size() || in[i] != '\\' || in[i + 1] != 'u') return std::nullopt;
            i += 2;
            auto low = read_hex4(in, i);
            if (!low || *low < 0xDC00 || *low > 0xDFFF) return std::nullopt;
            cp = 0x10000 + (((*cp - 0xD800) << 10) | (*low - 0xDC00));
          } else if (*cp >= 0xDC00 && *cp <= 0xDFFF) {
            return std::nullopt;
          }
          append_utf8(out, *cp);
          break;
        }
        default:
          return std::nullopt;
      }
      continue;
    }
    if (c < 0x20) return std::nullopt;
    out.push_back(static_cast<char>(c));
    ++i;
  }
  return std::nullopt;
}

std::optional<std::string_view> parse_json_number(std::string_view in, std::size_t& i) {
  const std::size_t start = i;
  if (i < in.size() && in[i] == '-') ++i;
  if (i >= in.size() || std::isdigit(static_cast<unsigned char>(in[i])) == 0) return std::nullopt;
  if (in[i] == '0') {
    ++i;
  } else {
    while (i < in.size() && std::isdigit(static_cast<unsigned char>(in[i])) != 0) ++i;
  }
  if (i < in.size() && in[i] == '.') {
    ++i;
    if (i >= in.size() || std::isdigit(static_cast<unsigned char>(in[i])) == 0) return std::nullopt;
    while (i < in.size() && std::isdigit(static_cast<unsigned char>(in[i])) != 0) ++i;
  }
  if (i < in.size() && (in[i] == 'e' || in[i] == 'E')) {
    ++i;
    if (i < in.size() && (in[i] == '+' || in[i] == '-')) ++i;
    if (i >= in.size() || std::isdigit(static_cast<unsigned char>(in[i])) == 0) return std::nullopt;
    while (i < in.size() && std::isdigit(static_cast<unsigned char>(in[i])) != 0) ++i;
  }
  return in.substr(start, i - start);
}

bool skip_json_value(std::string_view in, std::size_t& i, int depth);

bool skip_json_composite(std::string_view in, std::size_t& i, int depth, char open) {
  if (depth > 32) return false;
  const char close = open == '{' ? '}' : ']';
  ++i;
  skip_ws(in, i);
  if (i < in.size() && in[i] == close) {
    ++i;
    return true;
  }
  while (i < in.size()) {
    if (open == '{') {
      skip_ws(in, i);
      if (!parse_json_string(in, i)) return false;
      skip_ws(in, i);
      if (!eat(in, i, ':')) return false;
    }
    if (!skip_json_value(in, i, depth + 1)) return false;
    skip_ws(in, i);
    if (i < in.size() && in[i] == ',') {
      ++i;
      continue;
    }
    if (i < in.size() && in[i] == close) {
      ++i;
      return true;
    }
    return false;
  }
  return false;
}

bool consume_literal(std::string_view in, std::size_t& i, std::string_view lit) {
  if (in.size() < i + lit.size() || in.substr(i, lit.size()) != lit) return false;
  const std::size_t after = i + lit.size();
  if (after < in.size()) {
    const unsigned char c = static_cast<unsigned char>(in[after]);
    if (std::isalnum(c) != 0 || c == '_') return false;
  }
  i = after;
  return true;
}

bool skip_json_value(std::string_view in, std::size_t& i, int depth) {
  skip_ws(in, i);
  if (i >= in.size() || depth > 32) return false;
  const char c = in[i];
  if (c == '"') return parse_json_string(in, i).has_value();
  if (c == '-' || std::isdigit(static_cast<unsigned char>(c)) != 0) return parse_json_number(in, i).has_value();
  if (consume_literal(in, i, "null") || consume_literal(in, i, "true") || consume_literal(in, i, "false")) {
    return true;
  }
  if (c == '{' || c == '[') return skip_json_composite(in, i, depth, c);
  return false;
}

bool number_is_one(std::string_view token) {
  double value = 0;
  const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
  return parsed.ec == std::errc{} && parsed.ptr == token.data() + token.size() && value == 1.0;
}

bool number_is_spkid(std::string_view token, std::string_view spkid) {
  std::int64_t value = 0;
  const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
  return parsed.ec == std::errc{} && parsed.ptr == token.data() + token.size() && std::to_string(value) == spkid;
}

bool parse_spkid_field(std::string_view in, std::size_t& i, std::string& out, bool& present) {
  skip_ws(in, i);
  if (i >= in.size()) return false;
  if (in[i] == '"') {
    auto text = parse_json_string(in, i);
    if (!text) return false;
    out = std::move(*text);
    present = true;
    return true;
  }
  if (in[i] == '-' || std::isdigit(static_cast<unsigned char>(in[i])) != 0) {
    auto token = parse_json_number(in, i);
    if (!token) return false;
    out = std::string(*token);
    present = true;
    return true;
  }
  return skip_json_value(in, i, 1);
}

bool parse_result_object(std::string_view in, std::size_t& i, std::string& spkid, bool& present) {
  skip_ws(in, i);
  if (!eat(in, i, '{')) return false;
  skip_ws(in, i);
  present = false;
  if (i < in.size() && in[i] == '}') {
    ++i;
    return true;
  }
  while (i < in.size()) {
    skip_ws(in, i);
    auto key = parse_json_string(in, i);
    if (!key) return false;
    skip_ws(in, i);
    if (!eat(in, i, ':')) return false;
    if (*key == "spkid") {
      std::string value;
      bool got = false;
      if (!parse_spkid_field(in, i, value, got)) return false;
      if (got) {
        spkid = std::move(value);
        present = true;
      }
    } else if (!skip_json_value(in, i, 1)) {
      return false;
    }
    skip_ws(in, i);
    if (i < in.size() && in[i] == ',') {
      ++i;
      continue;
    }
    if (i < in.size() && in[i] == '}') {
      ++i;
      return true;
    }
    return false;
  }
  return false;
}

bool count_field_is_one(std::string_view in, std::size_t& i) {
  skip_ws(in, i);
  if (i >= in.size()) return false;
  if (in[i] == '"') {
    auto text = parse_json_string(in, i);
    return text && *text == "1";
  }
  if (in[i] == '-' || std::isdigit(static_cast<unsigned char>(in[i])) != 0) {
    auto token = parse_json_number(in, i);
    return token && number_is_one(*token);
  }
  return false;
}

bool lookup_is_one_spacecraft(std::string_view body, std::string_view spkid) {
  std::size_t i = 0;
  skip_ws(body, i);
  if (!eat(body, i, '{')) return false;
  bool count_one = false;
  bool saw_count = false;
  std::vector<std::string> spkids;
  skip_ws(body, i);
  if (i < body.size() && body[i] == '}') return false;
  while (i < body.size()) {
    skip_ws(body, i);
    auto key = parse_json_string(body, i);
    if (!key) return false;
    skip_ws(body, i);
    if (!eat(body, i, ':')) return false;
    if (*key == "count") {
      saw_count = true;
      count_one = count_field_is_one(body, i);
      if (i > body.size()) return false;
    } else if (*key == "result") {
      skip_ws(body, i);
      if (!eat(body, i, '[')) return false;
      skip_ws(body, i);
      if (i >= body.size() || body[i] != ']') {
        while (i < body.size()) {
          std::string id;
          bool present = false;
          if (!parse_result_object(body, i, id, present)) return false;
          if (!present) id.clear();
          spkids.push_back(std::move(id));
          skip_ws(body, i);
          if (i < body.size() && body[i] == ',') {
            ++i;
            continue;
          }
          break;
        }
      }
      skip_ws(body, i);
      if (!eat(body, i, ']')) return false;
    } else if (!skip_json_value(body, i, 1)) {
      return false;
    }
    skip_ws(body, i);
    if (i < body.size() && body[i] == ',') {
      ++i;
      continue;
    }
    if (i < body.size() && body[i] == '}') {
      ++i;
      break;
    }
    return false;
  }
  skip_ws(body, i);
  if (i != body.size() || !saw_count || !count_one || spkids.size() != 1) return false;
  const std::string& got = spkids[0];
  if (got == spkid) return true;
  return number_is_spkid(got, spkid);
}

std::string url_encode(std::string_view value) {
  static constexpr char k_hex[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(value.size());
  for (unsigned char c : value) {
    if (std::isalnum(c) != 0 || c == '-' || c == '_' || c == '.' || c == '~') {
      out.push_back(static_cast<char>(c));
    } else {
      out.push_back('%');
      out.push_back(k_hex[c >> 4]);
      out.push_back(k_hex[c & 0x0F]);
    }
  }
  return out;
}

// Horizons spacecraft id. A bare catalog number can name an asteroid.
std::string spacecraft_id(conjunction::CatalogNumber primary) {
  const std::int64_t spkid = -(static_cast<std::int64_t>(primary.value) + 100000);
  return std::to_string(spkid);
}

std::string format_horizons_time(conjunction::UtcTime time) {
  const auto day = std::chrono::floor<std::chrono::days>(time.instant);
  const std::chrono::year_month_day ymd{day};
  const auto since = time.instant - day;
  const auto hour = std::chrono::duration_cast<std::chrono::hours>(since);
  const auto minute = std::chrono::duration_cast<std::chrono::minutes>(since - hour);
  const auto second = std::chrono::duration_cast<std::chrono::seconds>(since - hour - minute);
  const auto milli = std::chrono::duration_cast<std::chrono::milliseconds>(since - hour - minute - second);
  const int year = static_cast<int>(ymd.year());
  const unsigned month = static_cast<unsigned>(ymd.month());
  const unsigned dom = static_cast<unsigned>(ymd.day());
  char buf[40];
  if (milli.count() == 0) {
    std::snprintf(
        buf,
        sizeof(buf),
        "%04d-%02u-%02u %02d:%02d:%02d",
        year,
        month,
        dom,
        static_cast<int>(hour.count()),
        static_cast<int>(minute.count()),
        static_cast<int>(second.count()));
  } else {
    std::snprintf(
        buf,
        sizeof(buf),
        "%04d-%02u-%02u %02d:%02d:%02d.%03d",
        year,
        month,
        dom,
        static_cast<int>(hour.count()),
        static_cast<int>(minute.count()),
        static_cast<int>(second.count()),
        static_cast<int>(milli.count()));
  }
  return buf;
}

void ensure_curl() {
  static const int once = [] {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    return 0;
  }();
  (void)once;
}

class HttpSession {
 public:
  HttpSession() {
    ensure_curl();
    curl_ = curl_easy_init();
  }

  ~HttpSession() {
    if (curl_ != nullptr) curl_easy_cleanup(curl_);
  }

  HttpSession(const HttpSession&) = delete;
  HttpSession& operator=(const HttpSession&) = delete;

  std::optional<std::string> get(const std::string& url) {
    if (curl_ == nullptr) return std::nullopt;
    std::string body;
    if (curl_easy_setopt(curl_, CURLOPT_URL, url.c_str()) != CURLE_OK) return std::nullopt;
    if (curl_easy_setopt(curl_, CURLOPT_USERAGENT, "satellite-conjunction-analysis/reference") != CURLE_OK) {
      return std::nullopt;
    }
    if (curl_easy_setopt(curl_, CURLOPT_TIMEOUT, 60L) != CURLE_OK) return std::nullopt;
    if (curl_easy_setopt(curl_, CURLOPT_FOLLOWLOCATION, 1L) != CURLE_OK) return std::nullopt;
    if (curl_easy_setopt(curl_, CURLOPT_NOSIGNAL, 1L) != CURLE_OK) return std::nullopt;
    if (curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, &conjunction_reference_curl_write) != CURLE_OK) {
      return std::nullopt;
    }
    if (curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &body) != CURLE_OK) return std::nullopt;
    if (curl_easy_setopt(curl_, CURLOPT_PROTOCOLS_STR, "https") != CURLE_OK) return std::nullopt;
    if (curl_easy_setopt(curl_, CURLOPT_REDIR_PROTOCOLS_STR, "https") != CURLE_OK) return std::nullopt;
    if (curl_easy_perform(curl_) != CURLE_OK) return std::nullopt;
    long status = 0;
    if (curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK) return std::nullopt;
    if (status != 200) return std::nullopt;
    return body;
  }

 private:
  CURL* curl_{nullptr};
};

std::string lookup_url(std::string_view spkid) {
  return "https://ssd.jpl.nasa.gov/api/horizons_lookup.api?format=json&group=sct&sstr=" + url_encode(spkid);
}

std::string vectors_url(const conjunction::reference::DueRequest& request, std::string_view spkid) {
  auto add = [](std::string& url, const char* key, std::string_view value) {
    url.push_back('&');
    url += key;
    url.push_back('=');
    url += url_encode(value);
  };
  std::string url = "https://ssd.jpl.nasa.gov/api/horizons.api?format=text";
  add(url, "COMMAND", "'" + std::string(spkid) + "'");
  add(url, "MAKE_EPHEM", "YES");
  add(url, "EPHEM_TYPE", "VECTORS");
  add(url, "CENTER", "'500@399'");
  add(url, "START_TIME", "'" + format_horizons_time(request.start) + "'");
  add(url, "STOP_TIME", "'" + format_horizons_time(request.stop) + "'");
  // A bare 60 asks for 60 steps. "60 sec" is rejected. One minute is the 60-second step.
  add(url, "STEP_SIZE", "'1 min'");
  add(url, "REF_PLANE", "FRAME");
  add(url, "REF_SYSTEM", "ICRF");
  add(url, "OUT_UNITS", "KM-S");
  add(url, "VEC_TABLE", "2");
  add(url, "CSV_FORMAT", "YES");
  add(url, "OBJ_DATA", "NO");
  add(url, "VEC_LABELS", "YES");
  add(url, "TIME_TYPE", "UT");
  add(url, "TIME_DIGITS", "FRACSEC");
  return url;
}

std::optional<std::string> read_file(const std::filesystem::path& path) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec) || ec) return std::nullopt;
  std::ifstream in(path, std::ios::in | std::ios::binary);
  if (!in) return std::nullopt;
  in.seekg(0, std::ios::end);
  const auto len = in.tellg();
  if (len < 0) return std::nullopt;
  std::string data(static_cast<std::size_t>(len), '\0');
  in.seekg(0, std::ios::beg);
  if (len > 0) {
    in.read(data.data(), len);
    if (!in) return std::nullopt;
  }
  return data;
}

}

namespace conjunction::reference {

std::optional<ReferenceEphemeris> parse_vectors(CatalogNumber primary, std::string_view body) {
  const auto lines = split_lines(body);
  if (!frame_and_units_ok(lines)) return std::nullopt;
  const auto markers = find_markers(lines);
  if (!markers) return std::nullopt;
  const TimeScale scale = timescale_before(lines, markers->soe);
  std::vector<EphemerisSample> samples;
  for (std::size_t i = markers->soe + 1; i < markers->eoe; ++i) {
    const auto line = trim(lines[i]);
    if (line.empty()) continue;
    auto sample = parse_sample(line, scale);
    if (!sample) return std::nullopt;
    samples.push_back(std::move(*sample));
  }
  if (samples.empty()) return std::nullopt;
  std::stable_sort(samples.begin(), samples.end(), [](const EphemerisSample& a, const EphemerisSample& b) {
    return a.time.instant < b.time.instant;
  });
  ReferenceEphemeris ephemeris;
  ephemeris.primary = primary;
  ephemeris.samples = std::move(samples);
  return ephemeris;
}

std::optional<ReferenceEphemeris> load_vectors_file(CatalogNumber primary, const std::filesystem::path& path) {
  auto body = read_file(path);
  if (!body) return std::nullopt;
  return parse_vectors(primary, *body);
}

std::optional<ReferenceEphemeris> fetch_horizons(const DueRequest& request) {
  const std::string spkid = spacecraft_id(request.primary);
  HttpSession http;
  const auto lookup = http.get(lookup_url(spkid));
  if (!lookup || !lookup_is_one_spacecraft(*lookup, spkid)) return std::nullopt;
  const auto body = http.get(vectors_url(request, spkid));
  if (!body) return std::nullopt;
  return parse_vectors(request.primary, *body);
}

}
