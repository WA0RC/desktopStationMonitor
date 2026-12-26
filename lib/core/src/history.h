// What each station did over the last 24 hours, from the device's own fetches
// (the feed only reports the present). Kept in RAM: a restart starts over.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "station_state.h"

namespace sdm {

constexpr int kHistorySlotSec = 300;  // 5 minutes
constexpr int kHistorySlots = 288;    // 24 hours
constexpr size_t kHistoryMaxStations = 16;

// A slot: 0 = no data, otherwise 1 + StationState.
inline uint8_t historySlot(StationState s) { return static_cast<uint8_t>(1 + static_cast<int>(s)); }
// The one to show when two share a slot or a pixel: an outage outweighs a
// good reading, and any reading outweighs none.
uint8_t worseSlot(uint8_t a, uint8_t b);

class StationHistory {
 public:
  // A state seen at `epoch` (wall clock, seconds). A gap since the previous
  // reading of up to `maxGapSec` is filled with the previous state (the poll
  // interval may be longer than a slot); a longer gap stays "no data".
  void record(const std::string& call, StationState s, int64_t epoch, int64_t maxGapSec);

  // The 24 h ending at `now`, oldest first, into `out` (kHistorySlots values).
  // False (and all zeros) for an unknown station.
  bool slots(const std::string& call, int64_t now, uint8_t* out) const;

  // When the current state began. `exact` is false when it hasn't changed
  // since the first reading, so `at` is only "at least since".
  struct Since {
    int64_t at = -1;
    bool exact = false;
  };
  Since since(const std::string& call) const;

 private:
  struct Track {
    std::string call;
    uint8_t slot[kHistorySlots] = {};
    int64_t lastSlot = -1;   // absolute slot number (epoch / kHistorySlotSec)
    int64_t lastEpoch = -1;
    StationState state = StationState::Unknown;
    Since since;
  };
  const Track* find(const std::string& call) const;
  std::vector<Track> tracks_;
};

}  // namespace sdm
