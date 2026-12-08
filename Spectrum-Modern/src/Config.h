// Build-time configuration: pins, strip length and limits.
//
// Edit the values below for your wiring, or override any of them without
// touching this file by passing -D flags (PlatformIO `build_flags`), e.g.
//   -D LED_COUNT=144 -D LED_PIN=5
#pragma once

// ------------------------------------------------------------- LED strip
#ifndef LED_COUNT
#define LED_COUNT 60  // number of WS2812B pixels
#endif
#ifndef LED_COLOR_ORDER
#define LED_COLOR_ORDER GRB  // WS2812B strips are GRB; change if red and green are swapped
#endif
#ifndef LED_VOLTAGE
#define LED_VOLTAGE 5
#endif
#ifndef LED_POWER_LIMIT_MA
// Current budget of the strip's power supply in mA. The driver lowers the
// brightness of bright frames so the total current stays below this value.
// Each pixel draws up to about 60 mA at full white. 0 disables the limit.
#define LED_POWER_LIMIT_MA 2000
#endif

// ------------------------------------------- pins, per chip family
#if defined(CONFIG_IDF_TARGET_ESP32S3)
#ifndef LED_PIN
#define LED_PIN 5
#endif
#ifndef MIC_SCK_PIN
#define MIC_SCK_PIN 12  // INMP441 SCK (bit clock)
#endif
#ifndef MIC_WS_PIN
#define MIC_WS_PIN 11  // INMP441 WS (word select)
#endif
#ifndef MIC_SD_PIN
#define MIC_SD_PIN 10  // INMP441 SD (data)
#endif
#ifndef IR_PIN
#define IR_PIN 13  // IR receiver output (VS1838B / TSOP38238)
#endif
#ifndef BUTTON_PIN
#define BUTTON_PIN 0  // BOOT button; -1 = no button
#endif
#ifndef STATUS_LED_PIN
#define STATUS_LED_PIN -1  // the S3 DevKit has an RGB pixel instead of a plain LED
#endif
#else  // classic ESP32 (DevKitC, NodeMCU-32S, WROOM-32 boards)
#ifndef LED_PIN
#define LED_PIN 23
#endif
#ifndef MIC_SCK_PIN
#define MIC_SCK_PIN 26
#endif
#ifndef MIC_WS_PIN
#define MIC_WS_PIN 25
#endif
#ifndef MIC_SD_PIN
#define MIC_SD_PIN 33
#endif
#ifndef IR_PIN
#define IR_PIN 27
#endif
#ifndef BUTTON_PIN
#define BUTTON_PIN 0  // BOOT button; -1 = no button
#endif
#ifndef STATUS_LED_PIN
#define STATUS_LED_PIN 2  // on-board blue LED; -1 = none
#endif
#endif

#ifndef BUTTON_ACTIVE_LOW
#define BUTTON_ACTIVE_LOW 1  // button connects the pin to GND
#endif

// ------------------------------------------------------------ audio
#ifndef MIC_SAMPLE_RATE
// 22.05 kHz covers the audible range used by the effects (up to 10 kHz) and
// keeps the FFT resolution at 21.5 Hz per bin.
#define MIC_SAMPLE_RATE 22050
#endif
#ifndef CALIBRATION_SECONDS
#define CALIBRATION_SECONDS 3
#endif

// ----------------------------------------------------------- remote
#ifndef REMOTE_LAYOUT
#define REMOTE_LAYOUT 0  // layout until another is chosen: 0 = WAVGAT, 1 = KEYES
#endif

// ------------------------------------------------------------ misc
#ifndef FRAME_INTERVAL_MS
#define FRAME_INTERVAL_MS 10  // 100 frames per second
#endif
#ifndef SERIAL_BAUD
#define SERIAL_BAUD 115200
#endif

#define SPECTRUM_FIRMWARE_VERSION "1.0.0"
