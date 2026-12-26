#include "tuning.h"

#include <cstdio>

namespace sdm {

namespace {

const int kBrightness[] = {26, 51, 77, 102, 128, 153, 179, 204, 230, 255};  // 10..100 %
const int kOnOff[] = {0, 1};
const int kSaverMinutes[] = {0, 5, 10, 15, 30, 60, 120, 240};
const int kSaverSeconds[] = {10, 30, 60, 120, 300, 600};
const int kStyles[] = {0, 1, 2, 3};
const int kRefreshMinutes[] = {0, 5, 15, 30, 60};
const int kPollSeconds[] = {30, 60, 120, 300, 600, 1800, 3600};
const int kStaleSeconds[] = {120, 300, 600, 900, 1800, 3600, 7200, 21600, 43200, 86400};

#define ROW(name, field, opts, fmt) {name, &Tuning::field, opts, sizeof opts / sizeof opts[0], TuneFmt::fmt}

constexpr size_t kStaleRow = 7;
constexpr size_t kPollRow = 6;

std::string duration(int seconds) {
  char b[16];
  if (seconds < 60) std::snprintf(b, sizeof b, "%d s", seconds);
  else if (seconds < 3600 || seconds % 3600) std::snprintf(b, sizeof b, "%d min", seconds / 60);
  else std::snprintf(b, sizeof b, "%d h", seconds / 3600);
  return b;
}

int styleIndex(const std::string& s) {
  for (int i = 0; i < 3; ++i)
    if (s == kSaverStyles[i]) return i + 1;
  return 0;
}

// Next choice up or down from v; v itself when there is none.
int next(const TuneRow& r, int v, int dir) {
  const bool wrap = r.fmt == TuneFmt::OnOff || r.fmt == TuneFmt::Style;
  if (dir > 0) {
    for (size_t i = 0; i < r.n; ++i)
      if (r.opts[i] > v) return r.opts[i];
    return wrap ? r.opts[0] : v;
  }
  for (size_t i = r.n; i-- > 0;)
    if (r.opts[i] < v) return r.opts[i];
  return wrap ? r.opts[r.n - 1] : v;
}

}  // namespace

const TuneRow kTuneRows[] = {
    ROW("Brightness", brightness, kBrightness, Percent),
    ROW("Schedule", scheduleOn, kOnOff, OnOff),
    ROW("Screensaver after", saverMinutes, kSaverMinutes, Minutes),
    ROW("Screensaver runs", saverSeconds, kSaverSeconds, Seconds),
    ROW("Screensaver style", saverStyle, kStyles, Style),
    ROW("Dark refresh", refreshMinutes, kRefreshMinutes, Minutes),
    ROW("Check feed every", pollSeconds, kPollSeconds, Seconds),
    ROW("No data after", staleSeconds, kStaleSeconds, Seconds),
};
const size_t kTuneRowCount = sizeof kTuneRows / sizeof kTuneRows[0];

bool Tuning::operator==(const Tuning& o) const {
  for (size_t i = 0; i < kTuneRowCount; ++i)
    if (this->*kTuneRows[i].field != o.*kTuneRows[i].field) return false;
  return true;
}

Tuning tuningFrom(const Config& cfg) {
  Tuning t;
  t.brightness = cfg.display.brightness;
  t.scheduleOn = cfg.schedule.enabled ? 1 : 0;
  t.saverMinutes = cfg.display.saverMinutes;
  t.saverSeconds = cfg.display.saverSeconds;
  t.saverStyle = styleIndex(cfg.display.saverStyle);
  t.refreshMinutes = cfg.display.refreshMinutes;
  t.pollSeconds = cfg.pollSeconds;
  t.staleSeconds = cfg.staleSeconds;
  return t;
}

void applyTuning(Config& cfg, const Tuning& t) {
  cfg.display.brightness = t.brightness;
  cfg.schedule.enabled = t.scheduleOn != 0;
  cfg.display.saverMinutes = t.saverMinutes;
  cfg.display.saverSeconds = t.saverSeconds;
  cfg.display.saverStyle = t.saverStyle >= 1 && t.saverStyle <= 3 ? kSaverStyles[t.saverStyle - 1] : "cycle";
  cfg.display.refreshMinutes = t.refreshMinutes;
  cfg.pollSeconds = t.pollSeconds;
  cfg.staleSeconds = t.staleSeconds;
}

bool tuneStep(Tuning& t, size_t row, int dir) {
  if (row >= kTuneRowCount) return false;
  const TuneRow& r = kTuneRows[row];
  const Tuning before = t;
  int& v = t.*r.field;
  v = next(r, v, dir);
  if (row == kStaleRow && t.staleSeconds < 2 * t.pollSeconds) t.staleSeconds = before.staleSeconds;
  if (row == kPollRow) {
    const TuneRow& s = kTuneRows[kStaleRow];
    while (t.staleSeconds < 2 * t.pollSeconds) {
      const int up = next(s, t.staleSeconds, 1);
      if (up == t.staleSeconds) break;
      t.staleSeconds = up;
    }
  }
  return t != before;
}

std::string tuneText(const TuneRow& row, int v) {
  char b[16];
  switch (row.fmt) {
    case TuneFmt::Percent:
      std::snprintf(b, sizeof b, "%d%%", (v * 100 + 127) / 255);
      return b;
    case TuneFmt::OnOff:
      return v ? "On" : "Always lit";
    case TuneFmt::Minutes:
      return v == 0 ? "Off" : duration(v * 60);
    case TuneFmt::Seconds:
      return duration(v);
    case TuneFmt::Style: {
      static const char* const names[] = {"Cycle", "Bounce", "Stars", "Mystify"};
      return v >= 0 && v <= 3 ? names[v] : "Cycle";
    }
  }
  return "";
}

}  // namespace sdm
