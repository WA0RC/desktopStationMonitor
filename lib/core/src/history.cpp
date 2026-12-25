#include "history.h"

#include <algorithm>
#include <cstring>

namespace sdm {

namespace {

int severity(uint8_t slot) {
  if (slot == 0) return 0;
  switch (static_cast<StationState>(slot - 1)) {
    case StationState::OnAir: return 1;
    case StationState::Maintenance: return 2;
    case StationState::Unknown: return 3;
    case StationState::Degraded: return 4;
    case StationState::OffAir: return 5;
  }
  return 0;
}

}  // namespace

uint8_t worseSlot(uint8_t a, uint8_t b) { return severity(b) > severity(a) ? b : a; }

const StationHistory::Track* StationHistory::find(const std::string& call) const {
  for (const auto& t : tracks_)
    if (t.call == call) return &t;
  return nullptr;
}

void StationHistory::record(const std::string& call, StationState s, int64_t epoch, int64_t maxGapSec) {
  if (epoch < 0) return;
  Track* t = const_cast<Track*>(find(call));
  if (!t) {
    if (tracks_.size() >= kHistoryMaxStations) return;
    tracks_.emplace_back();
    t = &tracks_.back();
    t->call = call;
  }
  const int64_t slot = epoch / kHistorySlotSec;
  const uint8_t v = historySlot(s);

  if (t->lastSlot < 0 || slot > t->lastSlot) {
    // New slots since the last reading: the previous state if the gap is
    // short, otherwise no data. At most a day's worth needs touching.
    const bool fill = t->lastSlot >= 0 && epoch - t->lastEpoch <= maxGapSec;
    const uint8_t gap = fill ? historySlot(t->state) : 0;
    const int64_t from = t->lastSlot < 0 ? slot : std::max(t->lastSlot + 1, slot - kHistorySlots + 1);
    for (int64_t i = from; i < slot; ++i) t->slot[i % kHistorySlots] = gap;
    t->slot[slot % kHistorySlots] = v;
    t->lastSlot = slot;
  } else if (t->lastSlot - slot < kHistorySlots) {
    // Same slot, or the clock stepped back a little: keep the worse reading.
    uint8_t& cell = t->slot[slot % kHistorySlots];
    cell = worseSlot(cell, v);
  }

  if (t->since.at < 0) {
    t->since = {epoch, false};
  } else if (s != t->state) {
    t->since = {epoch, true};
  }
  t->state = s;
  t->lastEpoch = epoch;
}

bool StationHistory::slots(const std::string& call, int64_t now, uint8_t* out) const {
  std::memset(out, 0, kHistorySlots);
  const Track* t = find(call);
  if (!t || t->lastSlot < 0 || now < 0) return false;
  const int64_t end = now / kHistorySlotSec;  // newest slot shown
  for (int i = 0; i < kHistorySlots; ++i) {
    const int64_t abs = end - (kHistorySlots - 1) + i;
    // Only slots that were recorded: older than a day, or after the last reading, are empty.
    if (abs <= t->lastSlot && t->lastSlot - abs < kHistorySlots) out[i] = t->slot[abs % kHistorySlots];
  }
  return true;
}

StationHistory::Since StationHistory::since(const std::string& call) const {
  const Track* t = find(call);
  return t ? t->since : Since{};
}

}  // namespace sdm
