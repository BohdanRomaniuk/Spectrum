// Spectrum-Modern: sound-reactive light for the ESP32.
//
// Hardware   ESP32 or ESP32-S3 board, INMP441 I2S microphone, WS2812B strip
//            (5 V), IR receiver (VS1838B / TSOP38238) with a 17-key WAVGAT
//            or KEYES remote, optional push button.
// Wiring     see docs/HARDWARE.md; pins and strip length are in src/Config.h.
// Library    FastLED (install it with the Library Manager).
// Board      any ESP32 board of the Arduino-ESP32 core 2.0.x or 3.x,
//            e.g. "ESP32 Dev Module".
//
// All the code lives in src/; this file only hands control over to it.

#if !defined(ARDUINO_ARCH_ESP32)
#error "Spectrum-Modern runs on ESP32 boards only (Tools > Board > esp32)."
#endif

#include "src/App.h"

void setup() { spectrum::appSetup(); }

void loop() { spectrum::appLoop(); }
