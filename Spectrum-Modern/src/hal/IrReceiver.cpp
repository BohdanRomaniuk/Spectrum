#include "IrReceiver.h"

#if defined(ARDUINO_ARCH_ESP32)

#include <Arduino.h>

namespace spectrum {

namespace {

// One NEC frame produces 34 edges; 256 entries hold several frames even if
// the main loop is blocked for a while (for example while flash is written).
const uint16_t kRingSize = 256;  // power of two
volatile uint32_t gRing[kRingSize];
volatile uint16_t gHead = 0;  // written only by the interrupt
volatile uint16_t gTail = 0;  // written only by the main loop
volatile uint32_t gDropped = 0;

void IRAM_ATTR onFallingEdge() {
  const uint32_t now = static_cast<uint32_t>(micros());
  const uint16_t head = gHead;
  const uint16_t next = static_cast<uint16_t>((head + 1) & (kRingSize - 1));
  if (next == gTail) {
    gDropped = gDropped + 1;
    return;
  }
  gRing[head] = now;
  gHead = next;
}

}  // namespace

bool IrReceiver::begin(int pin) {
  if (pin < 0) return false;
  // The receiver output is open-collector-like on some modules.
  pinMode(pin, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(pin), onFallingEdge, FALLING);
  return true;
}

bool IrReceiver::pop(uint32_t& edgeUs) {
  const uint16_t tail = gTail;
  if (tail == gHead) return false;
  edgeUs = gRing[tail];
  gTail = static_cast<uint16_t>((tail + 1) & (kRingSize - 1));
  return true;
}

uint32_t IrReceiver::dropped() const { return gDropped; }

}  // namespace spectrum

#endif  // ARDUINO_ARCH_ESP32
