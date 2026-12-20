// Guard for destructive actions (SD card format): the action only fires after
// the confirm button has been held down for kHoldMs without interruption, and
// the whole dialog cancels itself after kIdleMs without input.
// Times are millis()-style uint32 values; arithmetic is wrap-safe.
#pragma once
#include <cstdint>

namespace sdm {

class ConfirmGate {
 public:
  static constexpr uint32_t kHoldMs = 3000;
  static constexpr uint32_t kIdleMs = 30000;

  void open(uint32_t now);   // dialog shown
  void close();              // cancelled or done
  bool isOpen() const { return open_; }

  void activity(uint32_t now);   // any touch inside the dialog
  void holdStart(uint32_t now);  // confirm button pressed
  void holdEnd(uint32_t now);    // released or finger slid off: progress resets

  // 0..1 while held, 0 otherwise.
  float progress(uint32_t now) const;
  // True once (then the gate closes) when the hold completed.
  bool takeConfirmed(uint32_t now);
  // True once (then the gate closes) when the dialog sat idle too long.
  bool takeTimedOut(uint32_t now);

 private:
  bool open_ = false;
  bool holding_ = false;
  uint32_t holdStart_ = 0;
  uint32_t lastActivity_ = 0;
};

}  // namespace sdm
