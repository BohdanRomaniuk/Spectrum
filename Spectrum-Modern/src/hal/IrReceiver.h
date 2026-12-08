// Captures the falling edges of a demodulating IR receiver (VS1838B,
// TSOP38238 or similar) with a pin-change interrupt.
//
// The interrupt only stores a microsecond time stamp in a ring buffer; the
// NEC protocol is decoded later in the main loop (input/NecDecoder.h). This
// keeps the interrupt a few instructions long and leaves the RMT peripheral
// free for the LED strip.
#pragma once

#include <stdint.h>

namespace spectrum {

class IrReceiver {
 public:
  bool begin(int pin);
  // Oldest unread edge; false when the buffer is empty.
  bool pop(uint32_t& edgeUs);
  // Edges lost because the main loop did not read them in time.
  uint32_t dropped() const;
};

}  // namespace spectrum
