#include "screen_care.h"

namespace sdm {

CareMode ScreenCare::update(uint32_t now, bool lit, bool mainShown) {
  if (!lit) {
    if (mode_ == CareMode::Normal || mode_ == CareMode::Saver)
      enter(t_.refreshMs ? CareMode::Refresh : CareMode::Asleep, now);
    else if (mode_ == CareMode::Refresh && now - since_ >= t_.refreshMs)
      enter(CareMode::Asleep, now);
    return mode_;
  }
  switch (mode_) {
    case CareMode::Refresh:
    case CareMode::Asleep:
      enter(CareMode::Normal, now);
      break;
    case CareMode::Saver:
      if (!mainShown || now - since_ >= t_.saverMs) enter(CareMode::Normal, now);
      break;
    case CareMode::Normal:
      if (!mainShown) since_ = now;  // a setup screen is open: not quiet
      else if (t_.saverEveryMs && now - since_ >= t_.saverEveryMs) enter(CareMode::Saver, now);
      break;
  }
  return mode_;
}

void ScreenCare::touched(uint32_t now) {
  if (mode_ == CareMode::Saver) mode_ = CareMode::Normal;
  if (mode_ == CareMode::Normal) since_ = now;
}

void careShift(uint32_t step, int& dx, int& dy) {
  // Serpentine over the 25 offsets (0..24), then back along it (25..47).
  int i = static_cast<int>(step % kCareShiftSteps);
  if (i > 24) i = kCareShiftSteps - i;
  const int row = i / 5, col = i % 5;
  dy = row - 2;
  dx = (row % 2 == 0 ? col : 4 - col) - 2;
}

}  // namespace sdm
