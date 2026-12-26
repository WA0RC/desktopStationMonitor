// Image-retention care for the LCD panels. An LCD cell held at the same voltage
// for hours keeps a faint copy of the image; moving it, changing it, or not
// driving it at all lets that charge drain away.
//
// ScreenCare decides, once a second, what the screen should be doing:
//   Normal   the station screen (shifted a pixel at a time, see careShift)
//   Saver    an animated screensaver for a minute or so, every N quiet minutes
//   Refresh  backlight off: full-screen colours to exercise every pixel
//   Asleep   backlight off and the panel in sleep mode (cells not driven)
#pragma once
#include <cstdint>

namespace sdm {

enum class CareMode : uint8_t { Normal, Saver, Refresh, Asleep };

struct CareTiming {
  uint32_t saverEveryMs = 30 * 60 * 1000;  // 0 = no screensaver
  uint32_t saverMs = 60 * 1000;
  uint32_t refreshMs = 15 * 60 * 1000;     // 0 = sleep the panel at once
};

class ScreenCare {
 public:
  void configure(const CareTiming& t) { t_ = t; }

  // lit: the backlight should be on (schedule or recent touch).
  // mainShown: the station screen or the saver is up, not a setup screen.
  // Returns the mode to show now.
  CareMode update(uint32_t now, bool lit, bool mainShown);

  // A touch: ends the saver and restarts its countdown.
  void touched(uint32_t now);

  CareMode mode() const { return mode_; }

 private:
  void enter(CareMode m, uint32_t now) {
    mode_ = m;
    since_ = now;
  }

  CareTiming t_;
  CareMode mode_ = CareMode::Normal;
  uint32_t since_ = 0;  // Normal: quiet since; others: entered at
};

// Pixel-shift orbit: step 0, 1, 2... walks a 5x5 grid of offsets (-2..2 in
// each axis) one pixel at a time and back again, so every move is a single
// pixel and every offset is visited. Period kCareShiftSteps.
constexpr int kCareShiftSteps = 48;
void careShift(uint32_t step, int& dx, int& dy);

}  // namespace sdm
