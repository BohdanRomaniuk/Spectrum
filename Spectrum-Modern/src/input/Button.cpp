#include "Button.h"

namespace spectrum {

Button::Button()
    : raw_(false),
      stable_(false),
      rawChangedMs_(0),
      pressedMs_(0),
      longFired_(false),
      clickPending_(false),
      clickMs_(0) {}

ButtonEvent Button::update(bool pressedRaw, uint32_t nowMs) {
  if (pressedRaw != raw_) {
    raw_ = pressedRaw;
    rawChangedMs_ = nowMs;
  }

  if (raw_ != stable_ && nowMs - rawChangedMs_ >= kButtonDebounceMs) {
    stable_ = raw_;
    if (stable_) {
      pressedMs_ = nowMs;
      longFired_ = false;
    } else if (!longFired_) {
      if (clickPending_) {
        clickPending_ = false;
        return ButtonEvent::DoubleClick;
      }
      clickPending_ = true;
      clickMs_ = nowMs;
    }
  }

  if (stable_ && !longFired_ && nowMs - pressedMs_ >= kButtonLongPressMs) {
    longFired_ = true;
    clickPending_ = false;
    return ButtonEvent::LongPress;
  }

  if (clickPending_ && !stable_ && nowMs - clickMs_ > kButtonDoubleClickMs) {
    clickPending_ = false;
    return ButtonEvent::Click;
  }
  return ButtonEvent::None;
}

}  // namespace spectrum
