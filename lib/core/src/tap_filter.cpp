#include "tap_filter.h"

namespace sdm {

void TapFilter::reset() {
  pressing_ = releasing_ = false;
  sumX_ = sumY_ = 0;
  n_ = 0;
}

bool TapFilter::feed(bool down, int rawX, int rawY, uint32_t now) {
  if (down) {
    if (!pressing_) {
      if (haveTap_ && now - lastTap_ < kCooldownMs) return false;
      pressing_ = true;
      pressStart_ = now;
      sumX_ = sumY_ = 0;
      n_ = 0;
    }
    releasing_ = false;  // a short dropout inside one tap
    sumX_ += rawX;
    sumY_ += rawY;
    ++n_;
    return false;
  }
  if (!pressing_) return false;
  if (!releasing_) {
    releasing_ = true;
    releaseStart_ = now;
    return false;
  }
  if (now - releaseStart_ < kReleaseMs) return false;
  // Released long enough: the tap is over.
  const bool longEnough = releaseStart_ - pressStart_ >= kMinPressMs && n_ > 0;
  pressing_ = releasing_ = false;
  if (!longEnough) return false;
  x_ = static_cast<float>(sumX_) / n_;
  y_ = static_cast<float>(sumY_) / n_;
  haveTap_ = true;
  lastTap_ = now;
  return true;
}

}  // namespace sdm
