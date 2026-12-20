// Resistive touch calibration and display rotation.
//
// Calibration maps raw touch-controller readings to *native* panel coordinates
// (rotation 0, portrait for the CYD: 240x320) with an affine transform fitted
// from three taps. Rotations are then pure geometry, so one calibration covers
// all four orientations.
#pragma once
#include <cstdint>

namespace sdm {

struct TouchCal {
  bool valid = false;
  // nx = a*rx + b*ry + c ; ny = d*rx + e*ry + f
  float a = 0, b = 0, c = 0, d = 0, e = 0, f = 0;
};

struct Pt {
  float x, y;
};

// Fits a calibration from three raw readings of three native-coordinate
// targets. Fails (valid=false) if the points are collinear or the result is
// degenerate.
TouchCal fitTouchCal(const Pt raw[3], const Pt native[3]);

// Applies the calibration; returns false if cal is invalid.
bool applyTouchCal(const TouchCal& cal, float rx, float ry, float& nx, float& ny);

// Display size for a rotation, given native width/height (rotation 0).
void rotatedSize(int rotation, int nativeW, int nativeH, int& w, int& h);

// Native panel coordinates -> display coordinates for `rotation` (0..3).
// Same mapping LovyanGFX uses for touch in Panel_Device::convertRawXY():
// r&1 swaps the axes, r&2 mirrors x, rotations 1 and 2 mirror y.
void nativeToDisplay(int rotation, int nativeW, int nativeH, float nx, float ny, float& x, float& y);
void displayToNative(int rotation, int nativeW, int nativeH, float x, float y, float& nx, float& ny);

}  // namespace sdm
