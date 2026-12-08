// The device logic between the inputs (remote, button, console) and the
// strip: which effect runs with which settings, power and brightness, the
// on-strip feedback and the decision when to save.
//
// Remote control (effect layer):
//   1..9        select effect 1..9          0 (short)   effect 10
//   0 (hold 1.5 s)  calibrate the noise floor (keep the room quiet)
//   *           power on / off              #           next variant
//   left/right  horizontal parameter        up/down     vertical parameter
//   OK          switch to the global layer
// Global layer (the last pixel breathes): up/down = brightness, left/right =
// background glow, OK or 10 s without a key returns to the effect layer.
// Holding an arrow repeats it after 300 ms.
//
// Button: click = next effect, double click = power, long press = calibrate.
#pragma once

#include <stdint.h>

#include <vector>

#include "../audio/AudioFrame.h"
#include "../audio/InputConditioner.h"
#include "../core/Canvas.h"
#include "../input/Button.h"
#include "../input/Keys.h"
#include "../input/RemoteKeymap.h"
#include "Overlay.h"
#include "Settings.h"

namespace spectrum {

enum class Layer : uint8_t {
  Effect = 0,
  Global = 1,
};

class Engine {
 public:
  explicit Engine(EffectList& effects);

  void begin(uint16_t ledCount, const SettingsData& settings, uint32_t nowMs);
  void seedRandom(uint32_t seed) { random_ = Random(seed); }

  // ---- inputs
  void handleKey(const KeyEvent& event, uint32_t nowMs);
  void handleButton(ButtonEvent event, uint32_t nowMs);

  // ---- actions (also used by the serial console)
  void selectEffect(uint8_t index, uint32_t nowMs);
  void nextEffect(uint32_t nowMs);
  bool setVariant(uint8_t variant, uint32_t nowMs);
  void nextVariant(uint32_t nowMs);
  bool setParam(uint8_t index, int value, uint32_t nowMs);
  void stepAxis(Axis axis, int direction, uint32_t nowMs);
  void setPower(bool on, uint32_t nowMs);
  void setBrightnessLevel(int level, uint32_t nowMs);
  void setGlowLevel(int level, uint32_t nowMs);
  void setMicMode(MicMode mode, uint32_t nowMs);
  void toggleLayer(uint32_t nowMs);
  void requestCalibration(uint32_t nowMs);
  void resetSettings(uint32_t nowMs);

  // ---- feedback from the platform
  // True once after requestCalibration(); the platform then starts the
  // measurement and reports back with onCalibrationResult().
  bool takeCalibrationRequest();
  void onCalibrationResult(CalibrationStatus status, uint32_t nowMs);
  void setLearning(bool active, uint8_t learned) {
    learning_ = active;
    overlay_.setLearning(active, learned);
  }
  void onLearnResult(LearnResult result, uint32_t nowMs);

  // ---- output
  void render(const AudioFrame& audio, uint32_t nowMs, Canvas& canvas);
  // Brightness for the LED driver, including the power fade (0..255).
  uint8_t outputBrightness() const;
  // State of the on-board status LED.
  bool statusLed(uint32_t nowMs) const;

  // ---- state
  const SettingsData& settings() const { return settings_; }
  uint8_t effectIndex() const { return settings_.effect; }
  Effect& currentEffect() { return effects_.at(settings_.effect); }
  int findEffect(const char* name) const { return effects_.find(name); }
  const EffectSettings& currentEffectSettings() const { return settings_.effects[settings_.effect]; }
  Layer layer() const { return layer_; }
  bool poweredOn() const { return settings_.poweredOn != 0; }
  bool calibrating() const { return calibrating_; }
  // True when the settings changed and have been stable for a few seconds.
  bool takeSaveRequest(uint32_t nowMs);
  bool dirty() const { return dirty_; }
  void markSaved() { dirty_ = false; }

 private:
  void handleArrow(Key key, uint32_t nowMs);
  void startCrossfade(uint32_t nowMs);
  void touch(uint32_t nowMs);
  void changed(uint32_t nowMs);

  EffectList& effects_;
  SettingsData settings_;
  Overlay overlay_;
  Random random_;
  uint16_t ledCount_;

  std::vector<Rgb> effectFrame_;  // last effect output, before overlays
  std::vector<Rgb> snapshot_;     // frame the crossfade starts from
  bool crossfading_;
  uint32_t crossfadeStartMs_;

  Layer layer_;
  float powerLevel_;
  uint32_t lastRenderMs_;
  bool rendered_;
  uint32_t lastInputMs_;
  uint32_t statusUntilMs_;

  bool zeroLongPress_;
  bool learning_;
  bool calibrationRequested_;
  bool calibrating_;

  bool dirty_;
  uint32_t changedMs_;
};

}  // namespace spectrum
