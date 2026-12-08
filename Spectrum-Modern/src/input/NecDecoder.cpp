#include "NecDecoder.h"

namespace spectrum {

namespace {

// Edge-to-edge intervals in microseconds with generous tolerances: cheap
// receivers and remotes with weak batteries can be off by 10-15 %.
const uint32_t kLeaderMin = 12500;
const uint32_t kLeaderMax = 14700;
const uint32_t kRepeatMin = 10200;
const uint32_t kRepeatMax = 12300;
const uint32_t kZeroMin = 725;
const uint32_t kZeroMax = 1525;
const uint32_t kOneMin = 1750;
const uint32_t kOneMax = 2750;
// A repeat code follows the previous frame or repeat after 108 ms.
const uint32_t kRepeatWindow = 160000;

}  // namespace

NecDecoder::NecDecoder() { reset(); }

void NecDecoder::reset() {
  state_ = State::Idle;
  haveEdge_ = false;
  lastEdgeUs_ = 0;
  frameStartUs_ = 0;
  lastStartUs_ = 0;
  haveLast_ = false;
  bits_ = 0;
  count_ = 0;
  last_.raw = 0;
  last_.address = 0;
  last_.command = 0;
  last_.repeat = false;
}

bool NecDecoder::feed(uint32_t edgeUs, NecFrame& out) {
  if (!haveEdge_) {
    haveEdge_ = true;
    lastEdgeUs_ = edgeUs;
    return false;
  }
  const uint32_t interval = edgeUs - lastEdgeUs_;
  const uint32_t previousEdge = lastEdgeUs_;
  lastEdgeUs_ = edgeUs;

  if (state_ == State::Data) {
    if (interval >= kZeroMin && interval <= kZeroMax) {
      ++count_;
    } else if (interval >= kOneMin && interval <= kOneMax) {
      bits_ |= 1u << count_;
      ++count_;
    } else {
      // Broken frame; the interval may still be a leader or a repeat code
      // and is checked below.
      state_ = State::Idle;
    }
  }

  if (state_ == State::Data) {
    if (count_ < 32) return false;

    state_ = State::Idle;
    const uint8_t b0 = static_cast<uint8_t>(bits_);
    const uint8_t b1 = static_cast<uint8_t>(bits_ >> 8);
    const uint8_t b2 = static_cast<uint8_t>(bits_ >> 16);
    const uint8_t b3 = static_cast<uint8_t>(bits_ >> 24);
    if (static_cast<uint8_t>(b2 ^ b3) != 0xFF) return false;  // command check failed
    NecFrame frame;
    frame.raw = bits_;
    frame.address = static_cast<uint8_t>(b0 ^ b1) == 0xFF ? b0 : static_cast<uint16_t>(b0 | (b1 << 8));
    frame.command = b2;
    frame.repeat = false;
    last_ = frame;
    lastStartUs_ = frameStartUs_;
    haveLast_ = true;
    out = frame;
    return true;
  }

  if (interval >= kLeaderMin && interval <= kLeaderMax) {
    state_ = State::Data;
    frameStartUs_ = previousEdge;
    bits_ = 0;
    count_ = 0;
    return false;
  }

  if (interval >= kRepeatMin && interval <= kRepeatMax && haveLast_) {
    if (previousEdge - lastStartUs_ <= kRepeatWindow) {
      lastStartUs_ = previousEdge;
      out = last_;
      out.repeat = true;
      return true;
    }
    haveLast_ = false;  // too late: the key was released in between
  }
  return false;
}

}  // namespace spectrum
