// Turns decoded NEC frames into key events with press, hold and release.
//
// The NEC protocol has no release message: while a key is held the remote
// sends a short repeat code every 108 ms. A key therefore counts as released
// when the repeats stop for longer than kRemoteReleaseTimeoutMs.
#pragma once

#include <stdint.h>

#include "Keys.h"

namespace spectrum {

// Tolerates one lost repeat code (2 x 108 ms) before a key counts as released.
const uint32_t kRemoteReleaseTimeoutMs = 250;

class RemoteInput {
 public:
  RemoteInput();

  // A full frame (repeat = false) or a repeat code, already mapped to a key
  // (Key::None for unknown codes).
  void onFrame(Key key, bool repeat, uint32_t nowMs);
  // Emits the release event once the repeats have stopped.
  void update(uint32_t nowMs);
  bool takeEvent(KeyEvent& out);

  Key heldKey() const { return held_; }

 private:
  void push(Key key, KeyPhase phase, uint32_t holdMs);

  Key held_;
  uint32_t pressMs_;
  uint32_t lastSeenMs_;

  enum { kQueueSize = 8 };
  KeyEvent queue_[kQueueSize];
  uint8_t head_;
  uint8_t count_;
};

}  // namespace spectrum
