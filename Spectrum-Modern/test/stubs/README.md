# Stub headers for the ESP32 syntax check

These headers declare just enough of the Arduino-ESP32 core, ESP-IDF,
FreeRTOS, FastLED and Preferences for `make hal-check` to compile the
hardware layer (`src/hal`, `src/App.cpp`) on a PC. Every structure field
and function used by the firmware is declared with the name and type of
the real API, so a misspelt field or a wrong argument fails here as it
would on the ESP32. The stubs are never linked into a binary.

`STUB_IDF_MAJOR` selects the I2S driver generation (4 = legacy driver of
Arduino-ESP32 2.0.x, 5 = standard-mode driver of core 3.x), and
`CONFIG_IDF_TARGET_ESP32S3` selects the second I2S hardware version.
