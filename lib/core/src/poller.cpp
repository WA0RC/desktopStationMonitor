#include "poller.h"

namespace sdm {

uint32_t Poller::currentDelay() const {
  if (failures_ <= 0) return interval_;
  uint64_t d = kBackoffFirstMs;
  for (int i = 1; i < failures_ && d < kBackoffMaxMs; ++i) d *= 2;
  if (d > kBackoffMaxMs) d = kBackoffMaxMs;
  // Never retry slower than the normal interval would poll.
  if (d > interval_) d = interval_ > kBackoffFirstMs ? interval_ : kBackoffFirstMs;
  return static_cast<uint32_t>(d);
}

bool Poller::due(uint32_t now) const {
  if (fetching_) return false;
  if (immediate_) return true;
  return (now - base_) >= nextAt_;
}

void Poller::started(uint32_t) {
  fetching_ = true;
  immediate_ = false;
}

void Poller::succeeded(uint32_t now) {
  fetching_ = false;
  failures_ = 0;
  base_ = now;
  nextAt_ = interval_;
}

void Poller::failed(uint32_t now) {
  fetching_ = false;
  ++failures_;
  base_ = now;
  nextAt_ = currentDelay();
}

bool Poller::manualAllowed(uint32_t now) const {
  if (fetching_) return false;
  return !haveManual_ || (now - lastManual_) >= kManualMinGapMs;
}

bool Poller::requestManual(uint32_t now) {
  if (!manualAllowed(now)) return false;
  haveManual_ = true;
  lastManual_ = now;
  immediate_ = true;
  return true;
}

uint32_t Poller::msUntilNext(uint32_t now) const {
  if (fetching_ || immediate_) return 0;
  const uint32_t elapsed = now - base_;
  return elapsed >= nextAt_ ? 0 : nextAt_ - elapsed;
}

}  // namespace sdm
