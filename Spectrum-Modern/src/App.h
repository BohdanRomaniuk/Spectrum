// Firmware entry points, called from Spectrum-Modern.ino.
//
// Structure at run time:
//   core 0  audio task: I2S read -> InputConditioner -> AudioAnalyzer, one
//           analysis frame every 11.6 ms, published through a one-slot
//           FreeRTOS queue (the newest frame always wins);
//   core 1  Arduino loop: IR decoding, button, serial console, effect
//           rendering at 100 frames per second, LED output, saving.
#pragma once

namespace spectrum {

void appSetup();
void appLoop();

}  // namespace spectrum
