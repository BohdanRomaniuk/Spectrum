// Subset of the FastLED 3.x API used by the firmware.
#pragma once
#include <stdint.h>

enum EOrder { RGB = 0012, RBG = 0021, GRB = 0102, GBR = 0120, BRG = 0201, BGR = 0210 };
enum LEDColorCorrection { TypicalLEDStrip = 0xFFB0F0, UncorrectedColor = 0xFFFFFF };

struct CRGB {
  uint8_t r, g, b;
  enum HTMLColorCode { Black = 0x000000 };
  CRGB() : r(0), g(0), b(0) {}
  CRGB(HTMLColorCode code) : r((code >> 16) & 0xFF), g((code >> 8) & 0xFF), b(code & 0xFF) {}
  CRGB& setRGB(uint8_t nr, uint8_t ng, uint8_t nb) {
    r = nr;
    g = ng;
    b = nb;
    return *this;
  }
};

class CLEDController {};

template <uint8_t DATA_PIN, EOrder RGB_ORDER>
class WS2812B : public CLEDController {};

class CFastLED {
 public:
  template <template <uint8_t DATA_PIN, EOrder RGB_ORDER> class CHIPSET, uint8_t DATA_PIN, EOrder RGB_ORDER>
  static CLEDController& addLeds(CRGB* data, int count, int offset = 0);
  void setCorrection(LEDColorCorrection correction);
  void setMaxPowerInVoltsAndMilliamps(uint8_t volts, uint32_t milliamps);
  void setBrightness(uint8_t scale);
  void show();
};
extern CFastLED FastLED;
