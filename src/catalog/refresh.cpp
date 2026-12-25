#include "conjunction/catalog/refresh.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

// libcurl wants a C function pointer.
extern "C" std::size_t conjunction_catalog_curl_write(char* ptr, std::size_t size, std::size_t nmemb, void* userdata) {
  auto* body = static_cast<std::string*>(userdata);
  const std::size_t nbytes = size * nmemb;
  body->append(ptr, nbytes);
  return nbytes;
}

}

namespace conjunction::catalog {
namespace {

constexpr double k_deg_to_rad = std::numbers::pi / 180.0;
constexpr double k_deep_space_period_min = 225.0;
constexpr double k_minutes_per_day = 1440.0;

void skip_ws(std::string_view in, std::size_t& i) {
  while (i < in.size() && std::isspace(static_cast<unsigned char>(in[i])) != 0) ++i;
}

bool is_name_char(char c) {
  const unsigned char u = static_cast<unsigned char>(c);
  return std::isalnum(u) != 0 || c == '_' || c == '-' || c == ':';
}

bool starts_with_ci(std::string_view in, std::size_t i, std::string_view lit) {
  if (in.size() < i + lit.size()) return false;
  for (std::size_t k = 0; k < lit.size(); ++k) {
    const auto a = std::tolower(static_cast<unsigned char>(in[i + k]));
    const auto b = std::tolower(static_cast<unsigned char>(lit[k]));
    if (a != b) return false;
  }
  return true;
}

int hex_nibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::string url_decode(std::string_view in) {
  std::string out;
  out.reserve(in.size());
  for (std::size_t i = 0; i < in.size(); ++i) {
    if (in[i] == '%' && i + 2 < in.size()) {
      const int hi = hex_nibble(in[i + 1]);
      const int lo = hex_nibble(in[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out.push_back(static_cast<char>((hi << 4) | lo));
        i += 2;
        continue;
      }
    }
    out.push_back(in[i]);
  }
  return out;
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

std::string unescape_amp(std::string_view href) {
  std::string out;
  out.reserve(href.size());
  for (std::size_t i = 0; i < href.size();) {
    if (href.substr(i, 5) == "&amp;") {
      out.push_back('&');
      i += 5;
      continue;
    }
    out.push_back(href[i]);
    ++i;
  }
  return out;
}

void collect_query_values(
    std::string_view href,
    std::string_view key,
    std::vector<std::string>& out,
    std::unordered_set<std::string>& seen) {
  const std::string needle = std::string(key) + "=";
  std::size_t pos = 0;
  while (pos < href.size()) {
    const auto found = href.find(needle, pos);
    if (found == std::string_view::npos) return;
    if (found > 0) {
      const char prev = href[found - 1];
      if (prev != '?' && prev != '&') {
        pos = found + 1;
        continue;
      }
    }
    const std::size_t start = found + needle.size();
    std::size_t end = start;
    while (end < href.size() && href[end] != '&' && href[end] != '#' && href[end] != '"' && href[end] != '\'') {
      ++end;
    }
    std::string value = url_decode(href.substr(start, end - start));
    if (!value.empty() && seen.insert(value).second) out.push_back(std::move(value));
    pos = end;
  }
}

bool read_digits(std::string_view text, std::size_t& pos, int width, int& out) {
  if (pos + static_cast<std::size_t>(width) > text.size()) return false;
  int value = 0;
  for (int k = 0; k < width; ++k) {
    const unsigned char c = static_cast<unsigned char>(text[pos + static_cast<std::size_t>(k)]);
    if (std::isdigit(c) == 0) return false;
    value = value * 10 + (c - '0');
  }
  pos += static_cast<std::size_t>(width);
  out = value;
  return true;
}

bool eat_char(std::string_view text, std::size_t& pos, char expected) {
  if (pos >= text.size() || text[pos] != expected) return false;
  ++pos;
  return true;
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

std::optional<std::uint32_t> parse_hex4(std::string_view in, std::size_t& i) {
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

std::optional<std::string> parse_string(std::string_view in, std::size_t& i) {
  if (i >= in.size() || in[i] != '"') return std::nullopt;
  ++i;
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
          auto cp = parse_hex4(in, i);
          if (!cp) return std::nullopt;
          if (*cp >= 0xD800 && *cp <= 0xDBFF) {
            if (i + 1 >= in.size() || in[i] != '\\' || in[i + 1] != 'u') return std::nullopt;
            i += 2;
            auto low = parse_hex4(in, i);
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

std::optional<std::string> parse_number(std::string_view in, std::size_t& i) {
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
  return std::string(in.substr(start, i - start));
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

bool skip_value(std::string_view in, std::size_t& i, int depth);

bool skip_composite(std::string_view in, std::size_t& i, int depth, char open) {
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
      if (!parse_string(in, i)) return false;
      skip_ws(in, i);
      if (!eat_char(in, i, ':')) return false;
    }
    if (!skip_value(in, i, depth + 1)) return false;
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

bool skip_value(std::string_view in, std::size_t& i, int depth) {
  skip_ws(in, i);
  if (i >= in.size() || depth > 32) return false;
  const char c = in[i];
  if (c == '"') return parse_string(in, i).has_value();
  if (c == '-' || std::isdigit(static_cast<unsigned char>(c)) != 0) return parse_number(in, i).has_value();
  if (consume_literal(in, i, "null") || consume_literal(in, i, "true") || consume_literal(in, i, "false")) {
    return true;
  }
  if (c == '{' || c == '[') return skip_composite(in, i, depth, c);
  return false;
}

enum class FieldKind { null, number, string, bad };

struct Field {
  FieldKind kind{FieldKind::bad};
  std::string text{};
};

bool parse_field_value(std::string_view in, std::size_t& i, Field& field) {
  skip_ws(in, i);
  if (i >= in.size()) return false;
  const char c = in[i];
  if (c == '"') {
    auto text = parse_string(in, i);
    if (!text) return false;
    field.kind = FieldKind::string;
    field.text = std::move(*text);
    return true;
  }
  if (c == '-' || std::isdigit(static_cast<unsigned char>(c)) != 0) {
    auto text = parse_number(in, i);
    if (!text) return false;
    field.kind = FieldKind::number;
    field.text = std::move(*text);
    return true;
  }
  if (consume_literal(in, i, "null")) {
    field.kind = FieldKind::null;
    return true;
  }
  if (consume_literal(in, i, "true") || consume_literal(in, i, "false")) {
    field.kind = FieldKind::bad;
    return true;
  }
  if (c == '{' || c == '[') {
    if (!skip_composite(in, i, 0, c)) return false;
    field.kind = FieldKind::bad;
    return true;
  }
  return false;
}

std::optional<std::unordered_map<std::string, Field>> parse_object(std::string_view in, std::size_t& i) {
  skip_ws(in, i);
  if (!eat_char(in, i, '{')) return std::nullopt;
  std::unordered_map<std::string, Field> fields;
  skip_ws(in, i);
  if (i < in.size() && in[i] == '}') {
    ++i;
    return fields;
  }
  while (i < in.size()) {
    skip_ws(in, i);
    auto key = parse_string(in, i);
    if (!key) return std::nullopt;
    skip_ws(in, i);
    if (!eat_char(in, i, ':')) return std::nullopt;
    Field field;
    if (!parse_field_value(in, i, field)) return std::nullopt;
    fields.insert_or_assign(std::move(*key), std::move(field));
    skip_ws(in, i);
    if (i < in.size() && in[i] == ',') {
      ++i;
      continue;
    }
    if (i < in.size() && in[i] == '}') {
      ++i;
      return fields;
    }
    return std::nullopt;
  }
  return std::nullopt;
}

std::optional<UtcTime> parse_utc(std::string_view text) {
  if (text.size() < 10) return std::nullopt;
  int year = 0;
  int month = 0;
  int day = 0;
  std::size_t pos = 0;
  if (!read_digits(text, pos, 4, year) || !eat_char(text, pos, '-') || !read_digits(text, pos, 2, month) ||
      !eat_char(text, pos, '-') || !read_digits(text, pos, 2, day)) {
    return std::nullopt;
  }

  int hour = 0;
  int minute = 0;
  int second = 0;
  int millis = 0;
  if (pos < text.size() && text[pos] != 'Z' && text[pos] != 'z' && text[pos] != '+' && text[pos] != '-') {
    if (text[pos] != 'T' && text[pos] != 't' && text[pos] != ' ') return std::nullopt;
    ++pos;
    if (!read_digits(text, pos, 2, hour) || !eat_char(text, pos, ':') || !read_digits(text, pos, 2, minute) ||
        !eat_char(text, pos, ':') || !read_digits(text, pos, 2, second)) {
      return std::nullopt;
    }
    if (pos < text.size() && text[pos] == '.') {
      ++pos;
      int digits = 0;
      int frac = 0;
      const std::size_t frac_start = pos;
      while (pos < text.size() && std::isdigit(static_cast<unsigned char>(text[pos])) != 0) {
        if (digits < 3) frac = frac * 10 + (text[pos] - '0');
        ++digits;
        ++pos;
      }
      if (pos == frac_start) return std::nullopt;
      while (digits < 3) {
        frac *= 10;
        ++digits;
      }
      millis = frac;
    }
  }

  if (pos < text.size() && (text[pos] == 'Z' || text[pos] == 'z')) {
    ++pos;
  } else if (pos < text.size() && (text[pos] == '+' || text[pos] == '-')) {
    ++pos;
    int offset_hour = 0;
    int offset_minute = 0;
    if (!read_digits(text, pos, 2, offset_hour)) return std::nullopt;
    if (pos < text.size() && text[pos] == ':') ++pos;
    if (pos < text.size() && std::isdigit(static_cast<unsigned char>(text[pos])) != 0) {
      if (!read_digits(text, pos, 2, offset_minute)) return std::nullopt;
    }
    if (offset_hour != 0 || offset_minute != 0) return std::nullopt;
  }
  if (pos != text.size()) return std::nullopt;
  if (month < 1 || month > 12 || day < 1 || hour > 23 || minute > 59 || second > 59) return std::nullopt;

  const std::chrono::year_month_day ymd{
      std::chrono::year{year},
      std::chrono::month{static_cast<unsigned>(month)},
      std::chrono::day{static_cast<unsigned>(day)}};
  if (!ymd.ok()) return std::nullopt;
  const auto instant = std::chrono::sys_days{ymd} + std::chrono::hours{hour} + std::chrono::minutes{minute} +
                       std::chrono::seconds{second} + std::chrono::milliseconds{millis};
  return UtcTime{instant};
}

std::optional<double> parse_double(std::string_view raw) {
  double value = 0;
  const char* begin = raw.data();
  const char* end = begin + raw.size();
  const auto parsed = std::from_chars(begin, end, value);
  if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(value)) return std::nullopt;
  return value;
}

std::optional<std::uint32_t> parse_catalog_number(std::string_view raw) {
  if (raw.empty() || raw.find_first_of(".eE+-") != std::string_view::npos) return std::nullopt;
  std::uint64_t value = 0;
  const auto parsed = std::from_chars(raw.data(), raw.data() + raw.size(), value);
  if (parsed.ec != std::errc{} || parsed.ptr != raw.data() + raw.size()) return std::nullopt;
  if (value > std::numeric_limits<std::uint32_t>::max()) return std::nullopt;
  return static_cast<std::uint32_t>(value);
}

const Field* find_field(const std::unordered_map<std::string, Field>& fields, const char* key) {
  const auto it = fields.find(key);
  if (it == fields.end()) return nullptr;
  return &it->second;
}

std::optional<double> require_number(const std::unordered_map<std::string, Field>& fields, const char* key) {
  const Field* field = find_field(fields, key);
  if (field == nullptr || field->kind != FieldKind::number) return std::nullopt;
  return parse_double(field->text);
}

bool equals_ignore_case(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
  }
  return true;
}

Propagator choose_propagator(double mean_motion, const std::optional<std::string>& theory) {
  if (theory && equals_ignore_case(*theory, "SDP4")) return Propagator::sdp4;
  const double period_min = k_minutes_per_day / mean_motion;
  if (period_min >= k_deep_space_period_min) return Propagator::sdp4;
  return Propagator::sgp4;
}

std::optional<ElementSet> element_from_fields(
    const std::unordered_map<std::string, Field>& fields,
    ElementSetClass element_set_class) {
  const Field* norad = find_field(fields, "NORAD_CAT_ID");
  const Field* epoch_field = find_field(fields, "EPOCH");
  if (norad == nullptr || norad->kind != FieldKind::number) return std::nullopt;
  if (epoch_field == nullptr || epoch_field->kind != FieldKind::string) return std::nullopt;

  const auto catalog_number = parse_catalog_number(norad->text);
  const auto epoch = parse_utc(epoch_field->text);
  const auto mean_motion = require_number(fields, "MEAN_MOTION");
  const auto eccentricity = require_number(fields, "ECCENTRICITY");
  const auto inclination = require_number(fields, "INCLINATION");
  const auto raan = require_number(fields, "RA_OF_ASC_NODE");
  const auto arg_of_perigee = require_number(fields, "ARG_OF_PERICENTER");
  const auto mean_anomaly = require_number(fields, "MEAN_ANOMALY");
  const auto bstar = require_number(fields, "BSTAR");
  const auto mean_motion_dot = require_number(fields, "MEAN_MOTION_DOT");
  const auto mean_motion_ddot = require_number(fields, "MEAN_MOTION_DDOT");
  if (!catalog_number || !epoch || !mean_motion || !(*mean_motion > 0.0) || !eccentricity || !inclination || !raan ||
      !arg_of_perigee || !mean_anomaly || !bstar || !mean_motion_dot || !mean_motion_ddot) {
    return std::nullopt;
  }

  std::optional<std::string> theory;
  if (const Field* theory_field = find_field(fields, "MEAN_ELEMENT_THEORY")) {
    if (theory_field->kind == FieldKind::string) {
      theory = theory_field->text;
    } else if (theory_field->kind != FieldKind::null) {
      return std::nullopt;
    }
  }

  std::optional<UtcTime> decay;
  if (const Field* decay_field = find_field(fields, "DECAY_DATE")) {
    if (decay_field->kind == FieldKind::string) {
      decay = parse_utc(decay_field->text);
      if (!decay) return std::nullopt;
    } else if (decay_field->kind != FieldKind::null) {
      return std::nullopt;
    }
  }

  ElementSet element;
  element.catalog_number = CatalogNumber{*catalog_number};
  element.epoch = *epoch;
  element.element_set_class = element_set_class;
  element.propagator = choose_propagator(*mean_motion, theory);
  element.decay_epoch = decay;
  element.mean_motion_rev_per_day = *mean_motion;
  element.eccentricity = *eccentricity;
  element.inclination_rad = *inclination * k_deg_to_rad;
  element.raan_rad = *raan * k_deg_to_rad;
  element.arg_of_perigee_rad = *arg_of_perigee * k_deg_to_rad;
  element.mean_anomaly_rad = *mean_anomaly * k_deg_to_rad;
  element.bstar = *bstar;
  element.mean_motion_dot = *mean_motion_dot;
  element.mean_motion_ddot = *mean_motion_ddot;
  return element;
}

std::optional<std::vector<ElementSet>> parse_group_json(std::string_view json, ElementSetClass element_set_class) {
  std::size_t i = 0;
  skip_ws(json, i);
  if (!eat_char(json, i, '[')) return std::nullopt;
  std::vector<ElementSet> elements;
  skip_ws(json, i);
  if (i >= json.size()) return std::nullopt;
  if (json[i] != ']') {
    while (true) {
      auto fields = parse_object(json, i);
      if (!fields) return std::nullopt;
      auto element = element_from_fields(*fields, element_set_class);
      if (!element) return std::nullopt;
      elements.push_back(std::move(*element));
      skip_ws(json, i);
      if (i >= json.size()) return std::nullopt;
      if (json[i] == ',') {
        ++i;
        skip_ws(json, i);
        continue;
      }
      if (json[i] == ']') break;
      return std::nullopt;
    }
  }
  if (!eat_char(json, i, ']')) return std::nullopt;
  skip_ws(json, i);
  if (i != json.size()) return std::nullopt;
  return elements;
}

RefreshResult reject_previous(std::span<const ElementSet> previous) {
  RefreshResult result;
  result.outcome = RefreshOutcome::rejected;
  result.element_sets.assign(previous.begin(), previous.end());
  return result;
}

void upsert_standard(std::unordered_map<std::uint32_t, ElementSet>& by_id, const ElementSet& record) {
  const auto it = by_id.find(record.catalog_number.value);
  if (it == by_id.end()) {
    by_id.emplace(record.catalog_number.value, record);
    return;
  }
  if (record.epoch.instant > it->second.epoch.instant) it->second = record;
}

void upsert_supplemental(std::unordered_map<std::uint32_t, ElementSet>& by_id, const ElementSet& record) {
  const auto it = by_id.find(record.catalog_number.value);
  if (it == by_id.end()) {
    by_id.emplace(record.catalog_number.value, record);
    return;
  }
  const bool replaces_standard = it->second.element_set_class == ElementSetClass::standard;
  if (replaces_standard || record.epoch.instant > it->second.epoch.instant) it->second = record;
}

std::optional<std::string> read_file(const std::filesystem::path& path) {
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

bool append_class_directory(
    const std::filesystem::path& dir,
    ElementSetClass element_set_class,
    std::vector<GroupBody>& out) {
  std::error_code ec;
  if (!std::filesystem::is_directory(dir, ec) || ec) return false;

  std::vector<std::filesystem::path> files;
  std::filesystem::directory_iterator it(dir, ec);
  if (ec) return false;
  const std::filesystem::directory_iterator end;
  for (; it != end; it.increment(ec)) {
    if (ec) return false;
    std::error_code file_ec;
    if (!it->is_regular_file(file_ec)) {
      if (file_ec) return false;
      continue;
    }
    if (it->path().extension() == ".json") files.push_back(it->path());
  }
  std::sort(files.begin(), files.end());
  for (const auto& file : files) {
    auto body = read_file(file);
    if (!body || !parse_group_json(*body, element_set_class)) return false;
    out.push_back(GroupBody{element_set_class, std::move(*body)});
  }
  return true;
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
    if (curl_easy_setopt(curl_, CURLOPT_USERAGENT, "satellite-conjunction-analysis/catalog") != CURLE_OK) {
      return std::nullopt;
    }
    if (curl_easy_setopt(curl_, CURLOPT_TIMEOUT, 60L) != CURLE_OK) return std::nullopt;
    if (curl_easy_setopt(curl_, CURLOPT_FOLLOWLOCATION, 1L) != CURLE_OK) return std::nullopt;
    if (curl_easy_setopt(curl_, CURLOPT_NOSIGNAL, 1L) != CURLE_OK) return std::nullopt;
    if (curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, &conjunction_catalog_curl_write) != CURLE_OK) return std::nullopt;
    if (curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &body) != CURLE_OK) return std::nullopt;
    if (curl_easy_setopt(curl_, CURLOPT_PROTOCOLS_STR, "http,https") != CURLE_OK) return std::nullopt;
    if (curl_easy_setopt(curl_, CURLOPT_REDIR_PROTOCOLS_STR, "http,https") != CURLE_OK) return std::nullopt;

    if (curl_easy_perform(curl_) != CURLE_OK) return std::nullopt;
    long status = 0;
    if (curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK) return std::nullopt;
    if (status != 200) return std::nullopt;
    return body;
  }

 private:
  CURL* curl_{nullptr};
};

std::optional<std::vector<std::string>> fetch_names(HttpSession& http, const char* url, const char* key) {
  auto body = http.get(url);
  if (!body) return std::nullopt;
  return query_values_in_hrefs(*body, key);
}

std::optional<std::vector<GroupBody>> fetch_celestrak() {
  HttpSession http;
  const auto standard_names = fetch_names(http, "https://celestrak.org/NORAD/elements/", "GROUP");
  if (!standard_names) return std::nullopt;
  const auto supplemental_names = fetch_names(http, "https://celestrak.org/NORAD/elements/supplemental/", "FILE");
  if (!supplemental_names) return std::nullopt;

  std::vector<GroupBody> groups;
  groups.reserve(standard_names->size() + supplemental_names->size());
  for (const std::string& name : *standard_names) {
    const std::string url =
        "https://celestrak.org/NORAD/elements/gp.php?GROUP=" + url_encode(name) + "&FORMAT=json";
    auto body = http.get(url);
    if (!body) return std::nullopt;
    groups.push_back(GroupBody{ElementSetClass::standard, std::move(*body)});
  }
  for (const std::string& name : *supplemental_names) {
    const std::string url =
        "https://celestrak.org/NORAD/elements/supplemental/sup-gp.php?FILE=" + url_encode(name) + "&FORMAT=json";
    auto body = http.get(url);
    if (!body) return std::nullopt;
    groups.push_back(GroupBody{ElementSetClass::supplemental, std::move(*body)});
  }
  return groups;
}

}

std::vector<std::string> query_values_in_hrefs(std::string_view html, std::string_view key) {
  std::vector<std::string> values;
  std::unordered_set<std::string> seen;
  std::size_t i = 0;
  while (i + 4 <= html.size()) {
    if (!starts_with_ci(html, i, "href") || (i > 0 && is_name_char(html[i - 1]))) {
      ++i;
      continue;
    }
    std::size_t j = i + 4;
    while (j < html.size() && std::isspace(static_cast<unsigned char>(html[j])) != 0) ++j;
    if (j >= html.size() || html[j] != '=') {
      i = std::max(j, i + 1);
      continue;
    }
    ++j;
    while (j < html.size() && std::isspace(static_cast<unsigned char>(html[j])) != 0) ++j;
    if (j >= html.size()) break;
    char quote = 0;
    if (html[j] == '"' || html[j] == '\'') {
      quote = html[j];
      ++j;
    }
    const std::size_t value_begin = j;
    while (j < html.size()) {
      if (quote != 0) {
        if (html[j] == quote) break;
      } else if (std::isspace(static_cast<unsigned char>(html[j])) != 0 || html[j] == '>') {
        break;
      }
      ++j;
    }
    const std::string href = unescape_amp(html.substr(value_begin, j - value_begin));
    collect_query_values(href, key, values, seen);
    i = j + 1;
  }
  return values;
}

RefreshResult merge_groups(
    std::span<const ElementSet> previous,
    const std::optional<std::vector<GroupBody>>& groups) {
  if (!groups) return reject_previous(previous);

  std::vector<std::vector<ElementSet>> standard_groups;
  std::vector<std::vector<ElementSet>> supplemental_groups;
  for (const GroupBody& group : *groups) {
    auto parsed = parse_group_json(group.json, group.element_set_class);
    if (!parsed) return reject_previous(previous);
    if (group.element_set_class == ElementSetClass::supplemental) {
      supplemental_groups.push_back(std::move(*parsed));
    } else {
      standard_groups.push_back(std::move(*parsed));
    }
  }

  std::unordered_map<std::uint32_t, ElementSet> by_id;
  for (const auto& group : standard_groups) {
    for (const ElementSet& record : group) upsert_standard(by_id, record);
  }
  for (const auto& group : supplemental_groups) {
    for (const ElementSet& record : group) upsert_supplemental(by_id, record);
  }

  if (!previous.empty()) {
    const std::uint64_t merged_count = by_id.size();
    const std::uint64_t previous_count = previous.size();
    if (merged_count * 10 < previous_count * 9) return reject_previous(previous);
  }

  RefreshResult result;
  result.outcome = RefreshOutcome::applied;
  result.element_sets.reserve(by_id.size());
  for (auto& entry : by_id) result.element_sets.push_back(std::move(entry.second));
  std::sort(result.element_sets.begin(), result.element_sets.end(), [](const ElementSet& a, const ElementSet& b) {
    return a.catalog_number < b.catalog_number;
  });
  return result;
}

std::optional<std::vector<GroupBody>> load_group_directory(const std::filesystem::path& root) {
  std::error_code ec;
  if (!std::filesystem::is_directory(root, ec) || ec) return std::nullopt;
  std::vector<GroupBody> groups;
  if (!append_class_directory(root / "standard", ElementSetClass::standard, groups)) return std::nullopt;
  if (!append_class_directory(root / "supplemental", ElementSetClass::supplemental, groups)) return std::nullopt;
  return groups;
}

RefreshResult refresh(std::span<const ElementSet> previous) {
  return merge_groups(previous, fetch_celestrak());
}

}
