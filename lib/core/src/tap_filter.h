// Turns noisy resistive-touch samples into clean taps for calibration.
// A resistive panel flickers between pressed and released during one tap;
// without debouncing, one tap counts as several.
#pragma once
#include <cstdint>

namespace sdm {

class TapFilter {
 public:
  static constexpr uint32_t kReleaseMs = 120;   // must stay released this long
  static constexpr uint32_t kMinPressMs = 40;   // shorter presses are noise
  static constexpr uint32_t kCooldownMs = 400;  // ignore presses right after a tap

  // Feed one sample (every LVGL read, ~30 ms). Returns true once per tap;
  // x()/y() are then the average of the pressed samples.
  bool feed(bool down, int rawX, int rawY, uint32_t nowMs);
  float x() const { return x_; }
  float y() const { return y_; }
  bool pressed() const { return pressing_; }
  void reset();

 private:
  bool pressing_ = false;
  bool releasing_ = false;
  uint32_t pressStart_ = 0, releaseStart_ = 0, lastTap_ = 0;
  bool haveTap_ = false;
  int64_t sumX_ = 0, sumY_ = 0;
  uint32_t n_ = 0;
  float x_ = 0, y_ = 0;
};

// Squared distance between two raw points.
inline float rawDist2(float ax, float ay, float bx, float by) {
  return (ax - bx) * (ax - bx) + (ay - by) * (ay - by);
}

}  // namespace sdm
