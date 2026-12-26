#include "config.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>

namespace sdm {

namespace {

void err(std::vector<ConfigError>& errors, const std::string& field, const std::string& msg) {
  errors.push_back({field, msg});
}

void readInt(JsonVariantConst v, const char* field, int lo, int hi, int& out,
             std::vector<ConfigError>& errors) {
  if (v.isNull()) return;
  if (!v.is<int>()) return err(errors, field, "must be a whole number");
  const int x = v.as<int>();
  if (x < lo || x > hi)
    return err(errors, field, "must be " + std::to_string(lo) + ".." + std::to_string(hi));
  out = x;
}

void readBool(JsonVariantConst v, const char* field, bool& out, std::vector<ConfigError>& errors) {
  if (v.isNull()) return;
  if (!v.is<bool>()) return err(errors, field, "must be true or false");
  out = v.as<bool>();
}

void readString(JsonVariantConst v, const char* field, std::string& out, bool allowEmpty,
                std::vector<ConfigError>& errors) {
  if (v.isNull()) return;
  if (!v.is<const char*>()) return err(errors, field, "must be text");
  std::string s = v.as<const char*>();
  if (!allowEmpty && s.empty()) return err(errors, field, "must not be empty");
  out = s;
}

}  // namespace

const char* const kSaverStyles[3] = {"bounce", "stars", "mystify"};

int saverStyleIndex(const std::string& style, uint32_t n) {
  if (style == "cycle") return static_cast<int>(n % 3);
  for (int i = 0; i < 3; ++i)
    if (style == kSaverStyles[i]) return i;
  return -1;
}

bool parseConfig(const char* json, size_t len, Config& cfg, std::vector<ConfigError>& errors) {
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, json, len);
  if (e) {
    err(errors, "(file)", std::string("not valid JSON: ") + e.c_str());
    return false;
  }
  if (!doc.is<JsonObject>()) {
    err(errors, "(file)", "top level must be an object");
    return false;
  }
  Config c = cfg;

  JsonVariantConst wifi = doc["wifi"];
  if (!wifi.isNull()) {
    if (!wifi.is<JsonArrayConst>()) {
      err(errors, "wifi", "must be a list");
    } else {
      std::vector<WifiNet> nets;
      int i = 0;
      for (JsonVariantConst n : wifi.as<JsonArrayConst>()) {
        const std::string f = "wifi[" + std::to_string(i++) + "]";
        const char* ssid = n["ssid"] | "";
        if (!*ssid || std::string(ssid).size() > 32) {
          err(errors, f + ".ssid", "must be 1..32 characters");
          continue;
        }
        std::string pw = n["password"] | "";
        if (!pw.empty() && (pw.size() < 8 || pw.size() > 63)) {
          err(errors, f + ".password", "must be empty (open) or 8..63 characters");
          continue;
        }
        nets.push_back({ssid, pw});
      }
      c.wifi = nets;
    }
  }

  readString(doc["feed_url"], "feed_url", c.feedUrl, false, errors);
  if (c.feedUrl.rfind("https://", 0) != 0) {
    err(errors, "feed_url", "must start with https://");
    c.feedUrl = cfg.feedUrl;
  }
  readInt(doc["rev"], "rev", 0, 2000000000, c.rev, errors);
  readInt(doc["poll_seconds"], "poll_seconds", 30, 3600, c.pollSeconds, errors);
  readInt(doc["stale_seconds"], "stale_seconds", 120, 86400, c.staleSeconds, errors);
  readString(doc["timezone"], "timezone", c.timezone, false, errors);

  JsonVariantConst sch = doc["schedule"];
  if (!sch.isNull()) {
    readBool(sch["enabled"], "schedule.enabled", c.schedule.enabled, errors);
    if (!sch["on"].isNull()) {
      const int m = parseHhMm(sch["on"] | "");
      if (m < 0) err(errors, "schedule.on", "must be HH:MM");
      else c.schedule.onMinute = m;
    }
    if (!sch["off"].isNull()) {
      const int m = parseHhMm(sch["off"] | "");
      if (m < 0) err(errors, "schedule.off", "must be HH:MM");
      else c.schedule.offMinute = m;
    }
    JsonVariantConst days = sch["days"];
    if (!days.isNull()) {
      uint8_t mask = 0;
      bool ok = days.is<JsonArrayConst>();
      if (ok) {
        for (JsonVariantConst d : days.as<JsonArrayConst>()) {
          const int w = parseWeekday(d | "");
          if (w < 0) { ok = false; break; }
          mask |= static_cast<uint8_t>(1u << w);
        }
      }
      if (!ok) err(errors, "schedule.days", "must be a list like [\"mon\",\"tue\"]");
      else c.schedule.days = mask;
    }
  }

  JsonVariantConst disp = doc["display"];
  if (!disp.isNull()) {
    readInt(disp["rotation"], "display.rotation", 0, 3, c.display.rotation, errors);
    readInt(disp["brightness"], "display.brightness", 1, 255, c.display.brightness, errors);
    readBool(disp["invert"], "display.invert", c.display.invert, errors);
    readBool(disp["bgr"], "display.bgr", c.display.bgr, errors);
    int saver = c.display.saverMinutes;
    readInt(disp["saver_minutes"], "display.saver_minutes", 0, 240, saver, errors);
    if (saver > 0 && saver < 5) err(errors, "display.saver_minutes", "must be 0 (off) or 5..240");
    else c.display.saverMinutes = saver;
    readInt(disp["saver_seconds"], "display.saver_seconds", 10, 600, c.display.saverSeconds, errors);
    std::string style = c.display.saverStyle;
    readString(disp["saver_style"], "display.saver_style", style, false, errors);
    if (style == "cycle" || saverStyleIndex(style, 0) >= 0) c.display.saverStyle = style;
    else err(errors, "display.saver_style", "must be cycle, bounce, stars or mystify");
    readInt(disp["refresh_minutes"], "display.refresh_minutes", 0, 120, c.display.refreshMinutes, errors);
  }

  JsonVariantConst t = doc["touch"];
  if (!t.isNull()) {
    TouchCal tc;
    const char* keys[6] = {"a", "b", "c", "d", "e", "f"};
    float* vals[6] = {&tc.a, &tc.b, &tc.c, &tc.d, &tc.e, &tc.f};
    bool ok = true;
    for (int i = 0; i < 6; ++i) {
      JsonVariantConst v = t[keys[i]];
      if (!v.is<float>()) { ok = false; break; }
      *vals[i] = v.as<float>();
    }
    if (ok && std::fabs(tc.a * tc.e - tc.b * tc.d) > 1e-6f) {
      tc.valid = true;
      c.touch = tc;
    } else {
      err(errors, "touch", "invalid calibration; touch will be recalibrated");
      c.touch = TouchCal{};
    }
  }

  JsonVariantConst st = doc["stations"];
  if (!st.isNull()) {
    if (!st.is<JsonArrayConst>()) {
      err(errors, "stations", "must be a list");
    } else {
      std::vector<StationName> names;
      int i = 0;
      for (JsonVariantConst s : st.as<JsonArrayConst>()) {
        const std::string f = "stations[" + std::to_string(i++) + "]";
        const char* call = s["call"] | "";
        if (!*call) {
          err(errors, f + ".call", "must not be empty");
          continue;
        }
        names.push_back({call, s["label"] | ""});
      }
      c.stations = names;
    }
  }

  cfg = c;
  return true;
}

std::string serializeConfig(const Config& c) {
  JsonDocument doc;
  JsonArray wifi = doc["wifi"].to<JsonArray>();
  for (const auto& n : c.wifi) {
    JsonObject o = wifi.add<JsonObject>();
    o["ssid"] = n.ssid;
    o["password"] = n.password;
  }
  doc["rev"] = c.rev;
  doc["feed_url"] = c.feedUrl;
  doc["poll_seconds"] = c.pollSeconds;
  doc["stale_seconds"] = c.staleSeconds;
  doc["timezone"] = c.timezone;
  JsonObject sch = doc["schedule"].to<JsonObject>();
  sch["enabled"] = c.schedule.enabled;
  JsonArray days = sch["days"].to<JsonArray>();
  // Monday first, the way people write it.
  for (int i = 1; i <= 7; ++i)
    if ((c.schedule.days >> (i % 7)) & 1) days.add(weekdayName(i % 7));
  sch["on"] = formatHhMm(c.schedule.onMinute);
  sch["off"] = formatHhMm(c.schedule.offMinute);
  JsonObject d = doc["display"].to<JsonObject>();
  d["rotation"] = c.display.rotation;
  d["brightness"] = c.display.brightness;
  d["invert"] = c.display.invert;
  d["bgr"] = c.display.bgr;
  d["saver_minutes"] = c.display.saverMinutes;
  d["saver_seconds"] = c.display.saverSeconds;
  d["saver_style"] = c.display.saverStyle;
  d["refresh_minutes"] = c.display.refreshMinutes;
  if (c.touch.valid) {
    JsonObject t = doc["touch"].to<JsonObject>();
    t["a"] = c.touch.a; t["b"] = c.touch.b; t["c"] = c.touch.c;
    t["d"] = c.touch.d; t["e"] = c.touch.e; t["f"] = c.touch.f;
  }
  JsonArray st = doc["stations"].to<JsonArray>();
  for (const auto& s : c.stations) {
    JsonObject o = st.add<JsonObject>();
    o["call"] = s.call;
    o["label"] = s.label;
  }
  std::string out;
  serializeJsonPretty(doc, out);
  out += '\n';
  return out;
}

void upsertWifi(Config& cfg, const std::string& ssid, const std::string& password) {
  forgetWifi(cfg, ssid);
  cfg.wifi.insert(cfg.wifi.begin(), WifiNet{ssid, password});
}

bool forgetWifi(Config& cfg, const std::string& ssid) {
  const auto before = cfg.wifi.size();
  cfg.wifi.erase(std::remove_if(cfg.wifi.begin(), cfg.wifi.end(),
                                [&](const WifiNet& n) { return n.ssid == ssid; }),
                 cfg.wifi.end());
  return cfg.wifi.size() != before;
}

}  // namespace sdm
