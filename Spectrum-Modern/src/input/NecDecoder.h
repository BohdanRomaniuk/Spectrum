// Decoder for the NEC infrared protocol, used by WAVGAT, KEYES and most other
// low-cost remotes.
//
// A demodulating receiver (VS1838B, TSOP382xx) pulls its output low while it
// sees the 38 kHz carrier, so every "mark" of the protocol starts with a
// falling edge. The decoder only needs the times of these falling edges: the
// interval between two of them is a mark plus the following space, and the
// receiver's delay is the same on both edges, so it cancels out.
//
//   frame:  leader (9 ms mark + 4.5 ms space) = 13.5 ms,
//           32 bits, LSB first: 1.125 ms for a 0, 2.25 ms for a 1,
//           closing mark.            Bytes: address, ~address, command, ~command
//   repeat: 9 ms mark + 2.25 ms space = 11.25 ms, then a closing mark;
//           sent every 108 ms while the key is held.
//
// Extended NEC (16-bit address, no inverted address byte) is accepted too.
// The decoder is ISR-free: an interrupt only stores time stamps and feed() is
// called from the main loop.
#pragma once

#include <stdint.h>

namespace spectrum {

struct NecFrame {
  uint32_t raw;      // the 32 bits as received, first bit in bit 0
  uint16_t address;  // 8-bit address, or 16-bit address for extended NEC
  uint8_t command;
  bool repeat;       // true for a repeat code (key still held)
};

class NecDecoder {
 public:
  NecDecoder();

  // Feeds the time of one falling edge in microseconds (wrap-around safe).
  // Returns true and fills `out` when a frame or a repeat code is complete.
  bool feed(uint32_t edgeUs, NecFrame& out);
  void reset();

 private:
  enum class State : uint8_t { Idle, Data };

  State state_;
  bool haveEdge_;
  uint32_t lastEdgeUs_;
  uint32_t frameStartUs_;  // leader of the frame being received
  uint32_t lastStartUs_;   // leader of the last accepted frame or repeat
  bool haveLast_;
  uint32_t bits_;
  uint8_t count_;
  NecFrame last_;
};

}  // namespace spectrum
