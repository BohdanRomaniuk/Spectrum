#include "Settings.h"

#include <string.h>

#include "../audio/InputConditioner.h"

namespace spectrum {

namespace {

const uint8_t kBrightnessTable[kBrightnessLevels] = {6, 12, 22, 36, 56, 80, 110, 150, 200, 255};
const float kGlowTable[kGlowLevels] = {0.0f, 0.03f, 0.06f, 0.10f, 0.15f, 0.22f};

const uint8_t kDefaultBrightnessLevel = 6;
const uint8_t kDefaultGlowLevel = 2;

}  // namespace

uint8_t brightnessForLevel(uint8_t level) {
  return kBrightnessTable[level < kBrightnessLevels ? level : kBrightnessLevels - 1];
}

float glowForLevel(uint8_t level) { return kGlowTable[level < kGlowLevels ? level : kGlowLevels - 1]; }

int16_t constrainParam(const ParamSpec& spec, int value) {
  if (spec.wraps) {
    const int span = spec.max - spec.min + 1;
    int offset = (value - spec.min) % span;
    if (offset < 0) offset += span;
    return static_cast<int16_t>(spec.min + offset);
  }
  return static_cast<int16_t>(clampi(value, spec.min, spec.max));
}

void makeDefaultSettings(SettingsData& settings, const EffectList& effects) {
  memset(&settings, 0, sizeof(settings));
  settings.effect = 0;
  settings.poweredOn = 1;
  settings.brightness = kDefaultBrightnessLevel;
  settings.glow = kDefaultGlowLevel;
  settings.micMode = static_cast<uint8_t>(MicMode::Auto);
  for (uint8_t e = 0; e < kEffectCount; ++e) {
    const Effect& effect = effects.at(e);
    EffectSettings& target = settings.effects[e];
    target.variant = 0;
    for (uint8_t p = 0; p < effect.paramCount() && p < kMaxParams; ++p) target.params[p] = effect.param(p).def;
  }
}

bool sanitizeSettings(SettingsData& settings, const EffectList& effects) {
  bool clean = true;
  if (settings.effect >= kEffectCount) {
    settings.effect = 0;
    clean = false;
  }
  if (settings.poweredOn > 1) {
    settings.poweredOn = 1;
    clean = false;
  }
  if (settings.brightness >= kBrightnessLevels) {
    settings.brightness = kDefaultBrightnessLevel;
    clean = false;
  }
  if (settings.glow >= kGlowLevels) {
    settings.glow = kDefaultGlowLevel;
    clean = false;
  }
  if (settings.micMode >= kMicModeCount) {
    settings.micMode = static_cast<uint8_t>(MicMode::Auto);
    clean = false;
  }
  for (uint8_t e = 0; e < kEffectCount; ++e) {
    const Effect& effect = effects.at(e);
    EffectSettings& target = settings.effects[e];
    if (target.variant >= effect.variantCount()) {
      target.variant = 0;
      clean = false;
    }
    for (uint8_t p = 0; p < kMaxParams; ++p) {
      if (p >= effect.paramCount()) {
        if (target.params[p] != 0) clean = false;
        target.params[p] = 0;
        continue;
      }
      const int16_t fixed = constrainParam(effect.param(p), target.params[p]);
      if (fixed != target.params[p]) {
        target.params[p] = fixed;
        clean = false;
      }
    }
  }
  return clean;
}

}  // namespace spectrum
