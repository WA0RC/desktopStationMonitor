#include "touch_cal.h"

#include <cmath>

namespace sdm {

TouchCal fitTouchCal(const Pt raw[3], const Pt native[3]) {
  TouchCal cal;
  // Solve [rx ry 1] * [a d; b e; c f] = [nx ny] for three points (Cramer's rule).
  const double x1 = raw[0].x, y1 = raw[0].y, x2 = raw[1].x, y2 = raw[1].y, x3 = raw[2].x, y3 = raw[2].y;
  const double det = x1 * (y2 - y3) - y1 * (x2 - x3) + (x2 * y3 - x3 * y2);
  if (std::fabs(det) < 1000.0) return cal;  // raw points (12-bit) too close or collinear
  auto solve = [&](double v1, double v2, double v3, float& p, float& q, float& r) {
    p = static_cast<float>((v1 * (y2 - y3) - y1 * (v2 - v3) + (v2 * y3 - v3 * y2)) / det);
    q = static_cast<float>((x1 * (v2 - v3) - v1 * (x2 - x3) + (x2 * v3 - x3 * v2)) / det);
    r = static_cast<float>((x1 * (y2 * v3 - y3 * v2) - y1 * (x2 * v3 - x3 * v2) + v1 * (x2 * y3 - x3 * y2)) / det);
  };
  solve(native[0].x, native[1].x, native[2].x, cal.a, cal.b, cal.c);
  solve(native[0].y, native[1].y, native[2].y, cal.d, cal.e, cal.f);
  const bool finite = std::isfinite(cal.a) && std::isfinite(cal.b) && std::isfinite(cal.c) &&
                      std::isfinite(cal.d) && std::isfinite(cal.e) && std::isfinite(cal.f);
  // The linear part must be invertible.
  cal.valid = finite && std::fabs(cal.a * cal.e - cal.b * cal.d) > 1e-6f;
  return cal;
}

bool applyTouchCal(const TouchCal& cal, float rx, float ry, float& nx, float& ny) {
  if (!cal.valid) return false;
  nx = cal.a * rx + cal.b * ry + cal.c;
  ny = cal.d * rx + cal.e * ry + cal.f;
  return true;
}

void rotatedSize(int rotation, int nativeW, int nativeH, int& w, int& h) {
  if (rotation & 1) {
    w = nativeH;
    h = nativeW;
  } else {
    w = nativeW;
    h = nativeH;
  }
}

void nativeToDisplay(int rotation, int W, int H, float nx, float ny, float& x, float& y) {
  switch (rotation & 3) {
    case 0: x = nx; y = ny; break;
    case 1: x = ny; y = (W - 1) - nx; break;
    case 2: x = (W - 1) - nx; y = (H - 1) - ny; break;
    default: x = (H - 1) - ny; y = nx; break;
  }
}

void displayToNative(int rotation, int W, int H, float x, float y, float& nx, float& ny) {
  switch (rotation & 3) {
    case 0: nx = x; ny = y; break;
    case 1: nx = (W - 1) - y; ny = x; break;
    case 2: nx = (W - 1) - x; ny = (H - 1) - y; break;
    default: nx = y; ny = (H - 1) - x; break;
  }
}

}  // namespace sdm
