#include "schedule.h"

#include <cctype>
#include <cstdio>
#include <ctime>

namespace sdm {

bool Schedule::isOn(int wday, int minute) const {
  if (!enabled) return true;
  if (onMinute == offMinute) return false;
  auto dayOn = [this](int d) { return (days >> ((d % 7 + 7) % 7)) & 1; };
  if (onMinute < offMinute) return dayOn(wday) && minute >= onMinute && minute < offMinute;
  // Overnight window, e.g. 22:00-06:00.
  if (minute >= onMinute) return dayOn(wday);
  if (minute < offMinute) return dayOn(wday - 1);
  return false;
}

int parseHhMm(const std::string& s) {
  int h, m;
  char extra;
  if (std::sscanf(s.c_str(), "%d:%d%c", &h, &m, &extra) != 2) return -1;
  if (h < 0 || h > 23 || m < 0 || m > 59) return -1;
  return h * 60 + m;
}

std::string formatHhMm(int minute) {
  char b[8];
  std::snprintf(b, sizeof b, "%02d:%02d", (minute / 60) % 24, minute % 60);
  return b;
}

static const char* const kDays[7] = {"sun", "mon", "tue", "wed", "thu", "fri", "sat"};

int parseWeekday(const std::string& s) {
  if (s.size() < 3) return -1;
  std::string p;
  for (size_t i = 0; i < 3; ++i) p += static_cast<char>(std::tolower(static_cast<unsigned char>(s[i])));
  for (int i = 0; i < 7; ++i)
    if (p == kDays[i]) return i;
  return -1;
}

const char* weekdayName(int wday) { return kDays[((wday % 7) + 7) % 7]; }

bool localWdayMinute(int64_t epoch, int& wday, int& minute) {
  time_t t = static_cast<time_t>(epoch);
  struct tm tm {};
  if (!localtime_r(&t, &tm)) return false;
  wday = tm.tm_wday;
  minute = tm.tm_hour * 60 + tm.tm_min;
  return true;
}

}  // namespace sdm
