// Small display helpers: ages, countdowns, Wi-Fi bars, staleness.
#pragma once
#include <cstdint>
#include <string>

namespace sdm {

// "12 s", "4 min", "3 h", "2 d"
std::string formatAge(uint32_t seconds);

// "45 s", "1:05", "12:00"
std::string formatCountdown(uint32_t seconds);

// RSSI dBm -> 0..4 bars. 0 when not connected (rssi >= 0).
int rssiBars(int rssi);

// Is the data too old to trust?
//  haveData:        at least one good fetch so far
//  secsSinceOk:     seconds since the last good fetch (device clock, monotonic)
//  clockValid:      wall clock is set (NTP or feed time)
//  nowEpoch/generatedAt: wall time now and the feed's generated_at (-1 = missing)
bool isStale(bool haveData, uint32_t secsSinceOk, bool clockValid, int64_t nowEpoch,
             int64_t generatedAt, int staleSeconds);

}  // namespace sdm
