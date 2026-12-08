#include "RemoteInput.h"

namespace spectrum {

RemoteInput::RemoteInput() : held_(Key::None), pressMs_(0), lastSeenMs_(0), head_(0), count_(0) {}

void RemoteInput::push(Key key, KeyPhase phase, uint32_t holdMs) {
  if (count_ == kQueueSize) {
    // Drop the oldest event; the queue is only full if nobody reads it.
    head_ = static_cast<uint8_t>((head_ + 1) % kQueueSize);
    --count_;
  }
  KeyEvent& event = queue_[(head_ + count_) % kQueueSize];
  event.key = key;
  event.phase = phase;
  event.holdMs = holdMs;
  ++count_;
}

void RemoteInput::onFrame(Key key, bool repeat, uint32_t nowMs) {
  if (repeat) {
    if (held_ == Key::None || nowMs - lastSeenMs_ > kRemoteReleaseTimeoutMs + 100) return;
    lastSeenMs_ = nowMs;
    push(held_, KeyPhase::Hold, nowMs - pressMs_);
    return;
  }
  // A new full frame always starts a new press, even for the same key: the
  // remote sends a full frame only when a key goes down.
  if (held_ != Key::None) push(held_, KeyPhase::Release, lastSeenMs_ - pressMs_);
  held_ = key;
  if (key == Key::None) return;
  pressMs_ = nowMs;
  lastSeenMs_ = nowMs;
  push(key, KeyPhase::Press, 0);
}

void RemoteInput::update(uint32_t nowMs) {
  if (held_ != Key::None && nowMs - lastSeenMs_ > kRemoteReleaseTimeoutMs) {
    push(held_, KeyPhase::Release, lastSeenMs_ - pressMs_);
    held_ = Key::None;
  }
}

bool RemoteInput::takeEvent(KeyEvent& out) {
  if (count_ == 0) return false;
  out = queue_[head_];
  head_ = static_cast<uint8_t>((head_ + 1) % kQueueSize);
  --count_;
  return true;
}

}  // namespace spectrum
