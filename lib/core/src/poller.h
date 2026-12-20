// Poll timing: regular interval, backoff after failures, rate-limited manual refresh.
// All times are millis()-style uint32 values; arithmetic is wrap-safe.
#pragma once
#include <cstdint>

namespace sdm {

class Poller {
 public:
  static constexpr uint32_t kManualMinGapMs = 5000;
  static constexpr uint32_t kBackoffFirstMs = 15000;
  static constexpr uint32_t kBackoffMaxMs = 300000;

  explicit Poller(uint32_t intervalMs = 60000) : interval_(intervalMs) {}

  void setInterval(uint32_t ms) { interval_ = ms; }
  uint32_t interval() const { return interval_; }

  // True when a fetch should start now (never while one is running).
  bool due(uint32_t now) const;
  void started(uint32_t now);
  void succeeded(uint32_t now);
  void failed(uint32_t now);

  // Manual refresh: returns false when refused (fetch running, or within
  // kManualMinGapMs of the last manual request). On true, due() is true.
  bool requestManual(uint32_t now);
  bool manualAllowed(uint32_t now) const;

  // Milliseconds until the next scheduled fetch (0 if due / running).
  uint32_t msUntilNext(uint32_t now) const;

  bool fetching() const { return fetching_; }
  int failures() const { return failures_; }
  // Delay applied after the current failure streak.
  uint32_t currentDelay() const;

 private:
  uint32_t interval_;
  uint32_t nextAt_ = 0;  // relative to base_
  uint32_t base_ = 0;
  bool immediate_ = true;  // first fetch right away
  bool fetching_ = false;
  int failures_ = 0;
  bool haveManual_ = false;
  uint32_t lastManual_ = 0;
};

}  // namespace sdm
