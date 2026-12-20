#include "feed.h"

#include <ArduinoJson.h>

#include <cstdio>
#include <cstring>

namespace sdm {

namespace {

// Days from 1970-01-01 to y-m-d (proleptic Gregorian), Howard Hinnant's algorithm.
int64_t daysFromCivil(int64_t y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

bool digits(const char* s, int n, int& out) {
  out = 0;
  for (int i = 0; i < n; ++i) {
    if (s[i] < '0' || s[i] > '9') return false;
    out = out * 10 + (s[i] - '0');
  }
  return true;
}

// At most `max` bytes, never cutting a UTF-8 character in half.
std::string clip(const char* s, size_t max) {
  std::string out = s;
  if (out.size() <= max) return out;
  while (max > 0 && (static_cast<unsigned char>(out[max]) & 0xC0) == 0x80) --max;
  out.resize(max);
  return out;
}

// Entries without a label, or without a usable value or time, are skipped.
void readInfo(JsonVariantConst v, std::vector<StationInfo>& out) {
  for (JsonVariantConst e : v.as<JsonArrayConst>()) {
    if (out.size() >= kMaxInfo) return;
    StationInfo i;
    i.label = clip(e["label"] | "", kMaxInfoLabel);
    i.value = clip(e["value"] | "", kMaxInfoValue);
    i.at = parseIso8601(e["at"] | "");
    if (!i.label.empty() && (!i.value.empty() || i.at >= 0)) out.push_back(std::move(i));
  }
}

}  // namespace

int64_t epochFromUtc(int year, int month, int day, int hour, int min, int sec) {
  return daysFromCivil(year, static_cast<unsigned>(month), static_cast<unsigned>(day)) * 86400 + hour * 3600 +
         min * 60 + sec;
}

const char* certDateError(int64_t validFrom, int64_t validTo, int64_t now) {
  if (now <= kClockValidAfter) return nullptr;
  if (now > validTo) return "certificate expired";
  if (now < validFrom) return "certificate not valid yet (clock wrong?)";
  return nullptr;
}

int64_t parseIso8601(const char* s) {
  if (!s) return -1;
  int y, mo, d, h, mi, se;
  if (std::strlen(s) < 19) return -1;
  if (!digits(s, 4, y) || s[4] != '-' || !digits(s + 5, 2, mo) || s[7] != '-' ||
      !digits(s + 8, 2, d) || (s[10] != 'T' && s[10] != 't' && s[10] != ' ') ||
      !digits(s + 11, 2, h) || s[13] != ':' || !digits(s + 14, 2, mi) || s[16] != ':' ||
      !digits(s + 17, 2, se))
    return -1;
  if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || se > 60) return -1;
  const char* p = s + 19;
  if (*p == '.') {
    ++p;
    while (*p >= '0' && *p <= '9') ++p;
  }
  int offset = 0;
  if (*p == 'Z' || *p == 'z') {
    ++p;
  } else if (*p == '+' || *p == '-') {
    int oh, om;
    const int sign = *p == '-' ? -1 : 1;
    if (!digits(p + 1, 2, oh)) return -1;
    const char* q = p + 3;
    if (*q == ':') ++q;
    if (!digits(q, 2, om)) return -1;
    offset = sign * (oh * 3600 + om * 60);
    p = q + 2;
  } else {
    return -1;  // no zone: refuse to guess
  }
  if (*p != '\0') return -1;
  return epochFromUtc(y, mo, d, h, mi, se) - offset;
}

int64_t parseHttpDate(const char* s) {
  if (!s) return -1;
  static const char* const kMon[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  char wd[4] = {}, mon[4] = {}, zone[4] = {};
  int d, y, h, mi, se;
  if (std::sscanf(s, "%3s, %d %3s %d %d:%d:%d %3s", wd, &d, mon, &y, &h, &mi, &se, zone) != 8) return -1;
  if (std::strcmp(zone, "GMT") != 0 && std::strcmp(zone, "UTC") != 0) return -1;
  int m = -1;
  for (int i = 0; i < 12; ++i)
    if (std::strcmp(mon, kMon[i]) == 0) m = i + 1;
  if (m < 0 || d < 1 || d > 31 || y < 1970 || h > 23 || mi > 59 || se > 60) return -1;
  return epochFromUtc(y, m, d, h, mi, se);
}

bool parseFeed(const char* json, size_t len, Feed& out, std::string& err) {
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, json, len);
  if (e) {
    err = std::string("bad JSON: ") + e.c_str();
    return false;
  }
  JsonObject stations = doc["stations"].as<JsonObject>();
  if (stations.isNull()) {
    err = "no stations object";
    return false;
  }
  Feed f;
  const char* gen = doc["generated_at"] | "";
  f.generatedAt = parseIso8601(gen);
  for (JsonPair kv : stations) {
    Station st;
    st.call = kv.key().c_str();
    JsonObject o = kv.value().as<JsonObject>();
    if (o.isNull()) continue;
    st.rawState = o["state"] | "";
    st.detail = o["detail"] | "";
    st.state = parseState(st.rawState);
    st.reason = clip(o["reason"] | "", kMaxInfoValue);
    const std::string url = o["dashboard"] | "";
    if (url.size() <= kMaxDashboard && (url.rfind("https://", 0) == 0 || url.rfind("http://", 0) == 0))
      st.dashboard = url;
    readInfo(o["info"], st.info);
    f.stations.push_back(std::move(st));
  }
  if (f.stations.empty()) {
    err = "feed lists no stations";
    return false;
  }
  out = std::move(f);
  err.clear();
  return true;
}

void applyStationNames(Feed& feed, const std::vector<StationName>& names) {
  std::vector<Station> ordered;
  ordered.reserve(feed.stations.size());
  std::vector<bool> used(feed.stations.size(), false);
  for (const auto& n : names) {
    for (size_t i = 0; i < feed.stations.size(); ++i) {
      if (!used[i] && feed.stations[i].call == n.call) {
        used[i] = true;
        Station s = feed.stations[i];
        s.label = n.label;
        ordered.push_back(std::move(s));
        break;
      }
    }
  }
  for (size_t i = 0; i < feed.stations.size(); ++i)
    if (!used[i]) ordered.push_back(feed.stations[i]);
  feed.stations = std::move(ordered);
}

}  // namespace sdm
