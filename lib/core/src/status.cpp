#include "status.h"

#include <cstdio>

namespace sdm {

std::string formatAge(uint32_t s) {
  char b[24];
  if (s < 60) std::snprintf(b, sizeof b, "%u s", static_cast<unsigned>(s));
  else if (s < 3600) std::snprintf(b, sizeof b, "%u min", static_cast<unsigned>(s / 60));
  else if (s < 86400) std::snprintf(b, sizeof b, "%u h", static_cast<unsigned>(s / 3600));
  else std::snprintf(b, sizeof b, "%u d", static_cast<unsigned>(s / 86400));
  return b;
}

std::string formatCountdown(uint32_t s) {
  char b[24];
  if (s < 60) std::snprintf(b, sizeof b, "%u s", static_cast<unsigned>(s));
  else std::snprintf(b, sizeof b, "%u:%02u", static_cast<unsigned>(s / 60), static_cast<unsigned>(s % 60));
  return b;
}

int rssiBars(int rssi) {
  if (rssi >= 0) return 0;
  if (rssi >= -55) return 4;
  if (rssi >= -67) return 3;
  if (rssi >= -78) return 2;
  if (rssi >= -88) return 1;
  return 0;
}

bool isStale(bool haveData, uint32_t secsSinceOk, bool clockValid, int64_t nowEpoch,
             int64_t generatedAt, int staleSeconds) {
  if (!haveData) return true;
  if (secsSinceOk > static_cast<uint32_t>(staleSeconds)) return true;
  // A feed that answers but stopped updating (worker cache, upstream outage).
  if (clockValid && generatedAt > 0 && nowEpoch - generatedAt > staleSeconds) return true;
  return false;
}

}  // namespace sdm
