// I2S input for INMP441-type MEMS microphones.
//
// The bus runs as master with 32-bit Philips slots and both slots enabled,
// so one or two microphones work without configuration (see
// audio/InputConditioner.h). The implementation uses the I2S "standard
// mode" driver on ESP-IDF 5 and later (Arduino-ESP32 core 3.x) and the
// legacy driver on ESP-IDF 4.4 (core 2.0.x).
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace spectrum {

class I2sMicrophone {
 public:
  I2sMicrophone() : ready_(false) {}

  bool begin(int sckPin, int wsPin, int sdPin, uint32_t sampleRate);
  void end();
  bool ready() const { return ready_; }

  // Reads up to `frames` stereo frames (left word, right word) and returns
  // how many arrived before the timeout.
  size_t read(int32_t* buffer, size_t frames, uint32_t timeoutMs);

 private:
  bool ready_;
};

}  // namespace spectrum
