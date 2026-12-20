// Keeps the screen lit until nobody has touched it for kIdleMs.
// Starts active, so the screen is lit after boot. Once expired it stays
// expired until the next touch, including across the millis() wrap.
#pragma once
#include <cstdint>

namespace sdm {

class IdleTimer {
 public:
  static constexpr uint32_t kIdleMs = 15 * 60 * 1000;

  void touch(uint32_t now) {
    last_ = now;
    active_ = true;
  }
  // Call at least once every 49 days (the app calls it every second).
  bool active(uint32_t now) {
    if (active_ && now - last_ >= kIdleMs) active_ = false;
    return active_;
  }

 private:
  bool active_ = true;
  uint32_t last_ = 0;
};

}  // namespace sdm
