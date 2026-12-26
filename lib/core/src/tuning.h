#pragma once
// The settings that can be changed on the device's "Display & timing" page,
// with the choices it steps through. Every choice is valid in config.json.
#include <cstddef>
#include <string>

#include "config.h"

namespace sdm {

struct Tuning {
  int brightness = 200;    // 1..255
  int scheduleOn = 1;      // 0 = always lit
  int saverMinutes = 30;   // 0 = off
  int saverSeconds = 60;
  int saverStyle = 0;      // 0 = cycle, 1.. = kSaverStyles[n - 1]
  int refreshMinutes = 15; // 0 = sleep at once
  int pollSeconds = 60;
  int staleSeconds = 600;

  bool operator==(const Tuning& o) const;
  bool operator!=(const Tuning& o) const { return !(*this == o); }
};

Tuning tuningFrom(const Config& cfg);
void applyTuning(Config& cfg, const Tuning& t);

enum class TuneFmt { Percent, OnOff, Minutes, Seconds, Style };

struct TuneRow {
  const char* name;
  int Tuning::*field;
  const int* opts;
  size_t n;
  TuneFmt fmt;
};

extern const TuneRow kTuneRows[];
extern const size_t kTuneRowCount;

// The next choice up (dir > 0) or down. A value from the file that isn't one
// of the choices moves to the nearest choice in that direction. Numbers stop
// at the ends; on/off and the style wrap around. Keeps "no data after" at
// least twice the fetch interval, so one late fetch doesn't show NO DATA.
// Returns false when nothing changed.
bool tuneStep(Tuning& t, size_t row, int dir);

// "78%", "30 min", "2 h", "Off", "Always lit", "Cycle"...
std::string tuneText(const TuneRow& row, int value);

}  // namespace sdm
