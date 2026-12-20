// Backlight schedule: on during [on, off) local time on the selected days.
#pragma once
#include <cstdint>
#include <string>

namespace sdm {

struct Schedule {
  bool enabled = true;
  uint8_t days = 0x3E;  // bit 0 = Sunday ... bit 6 = Saturday; default Mon-Fri
  int onMinute = 7 * 60;
  int offMinute = 18 * 60;

  // wday: 0 = Sunday (struct tm convention); minute: 0..1439 local.
  // A window with off < on runs past midnight; it belongs to the day it starts on.
  bool isOn(int wday, int minute) const;
};

// "07:30" -> 450; -1 on error.
int parseHhMm(const std::string& s);
std::string formatHhMm(int minute);

// "mon" -> 1 ... "sun" -> 0; -1 on error. Case-insensitive, 3+ letters.
int parseWeekday(const std::string& s);
const char* weekdayName(int wday);

// Local weekday and minute-of-day for an epoch, using the process TZ
// (setenv("TZ", posix, 1); tzset() first). Returns false if conversion fails.
bool localWdayMinute(int64_t epoch, int& wday, int& minute);

}  // namespace sdm
