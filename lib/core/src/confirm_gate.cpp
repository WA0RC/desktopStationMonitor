#include "confirm_gate.h"

namespace sdm {

void ConfirmGate::open(uint32_t now) {
  open_ = true;
  holding_ = false;
  lastActivity_ = now;
}

void ConfirmGate::close() {
  open_ = false;
  holding_ = false;
}

void ConfirmGate::activity(uint32_t now) {
  if (open_) lastActivity_ = now;
}

void ConfirmGate::holdStart(uint32_t now) {
  if (!open_) return;
  holding_ = true;
  holdStart_ = now;
  lastActivity_ = now;
}

void ConfirmGate::holdEnd(uint32_t now) {
  holding_ = false;
  if (open_) lastActivity_ = now;
}

float ConfirmGate::progress(uint32_t now) const {
  if (!open_ || !holding_) return 0.0f;
  const uint32_t held = now - holdStart_;
  return held >= kHoldMs ? 1.0f : static_cast<float>(held) / kHoldMs;
}

bool ConfirmGate::takeConfirmed(uint32_t now) {
  if (!open_ || !holding_ || now - holdStart_ < kHoldMs) return false;
  close();
  return true;
}

bool ConfirmGate::takeTimedOut(uint32_t now) {
  if (!open_ || holding_ || now - lastActivity_ < kIdleMs) return false;
  close();
  return true;
}

}  // namespace sdm
