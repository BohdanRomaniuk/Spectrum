// Debounced push button with click, double click and long press.
//
// A single click is reported only after the double-click window has passed,
// so the three gestures never overlap.
#pragma once

#include <stdint.h>

namespace spectrum {

enum class ButtonEvent : uint8_t {
  None = 0,
  Click,
  DoubleClick,
  LongPress,
};

const uint32_t kButtonDebounceMs = 25;
const uint32_t kButtonLongPressMs = 900;
const uint32_t kButtonDoubleClickMs = 320;

class Button {
 public:
  Button();

  // `pressedRaw` is the undebounced input level (true = pressed). Call often
  // (every few milliseconds); returns at most one event per call.
  ButtonEvent update(bool pressedRaw, uint32_t nowMs);
  bool pressed() const { return stable_; }

 private:
  bool raw_;
  bool stable_;
  uint32_t rawChangedMs_;
  uint32_t pressedMs_;
  bool longFired_;
  bool clickPending_;
  uint32_t clickMs_;
};

}  // namespace spectrum
