// User settings that survive a power cycle.
//
// The structure is stored as one versioned, checksummed record (see
// core/Persist.h). Anything read back is passed through sanitizeSettings(),
// so even a record written by another firmware build can never put an effect
// parameter out of range.
#pragma once

#include <stdint.h>

#include "../effects/EffectList.h"

namespace spectrum {

const uint8_t kBrightnessLevels = 10;
const uint8_t kGlowLevels = 6;

struct EffectSettings {
  uint8_t variant;
  uint8_t reserved;
  int16_t params[kMaxParams];
};

struct SettingsData {
  uint8_t effect;      // 0..kEffectCount-1
  uint8_t poweredOn;   // 0 or 1
  uint8_t brightness;  // index into the brightness table
  uint8_t glow;        // index into the glow table
  uint8_t micMode;     // MicMode
  uint8_t reserved[3];
  EffectSettings effects[kEffectCount];
};

const uint32_t kSettingsMagic = 0x43455053u;  // "SPEC"
const uint16_t kSettingsVersion = 1;

// LED brightness (0..255) for a brightness level. The steps are roughly
// logarithmic because the eye judges brightness in ratios.
uint8_t brightnessForLevel(uint8_t level);
// Background glow (0..1) for a glow level; level 0 switches it off.
float glowForLevel(uint8_t level);

void makeDefaultSettings(SettingsData& settings, const EffectList& effects);
// Forces every field into its valid range. Returns true if nothing had to
// be changed.
bool sanitizeSettings(SettingsData& settings, const EffectList& effects);

// Clamps (or wraps, for circular parameters) a parameter value.
int16_t constrainParam(const ParamSpec& spec, int value);

}  // namespace spectrum
