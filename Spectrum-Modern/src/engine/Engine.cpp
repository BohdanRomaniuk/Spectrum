#include "Engine.h"

#include <string.h>

#include "../core/MathUtil.h"

namespace spectrum {

namespace {

const uint32_t kCrossfadeMs = 350;
const float kPowerFadeSeconds = 0.5f;
const uint32_t kArrowRepeatDelayMs = 300;
const uint32_t kCalibrationHoldMs = 1500;
const uint32_t kLayerTimeoutMs = 10000;
const uint32_t kSaveDelayMs = 5000;
const uint32_t kStatusBlinkMs = 80;

// Indicator colours: horizontal parameter, vertical parameter, brightness,
// glow, effect number, variant number.
const Rgb kHorizontalColor = {0, 190, 255};
const Rgb kVerticalColor = {255, 120, 0};
const Rgb kBrightnessColor = {255, 255, 255};
const Rgb kGlowColor = {150, 0, 255};
const Rgb kEffectColor = {255, 255, 255};
const Rgb kVariantColor = {255, 200, 0};

const Rgb kGood = {0, 255, 40};
const Rgb kWarning = {255, 110, 0};
const Rgb kFailure = {255, 0, 0};

bool isArrow(Key key) { return key == Key::Up || key == Key::Down || key == Key::Left || key == Key::Right; }

}  // namespace

Engine::Engine(EffectList& effects)
    : effects_(effects),
      ledCount_(0),
      crossfading_(false),
      crossfadeStartMs_(0),
      layer_(Layer::Effect),
      powerLevel_(0.0f),
      lastRenderMs_(0),
      rendered_(false),
      lastInputMs_(0),
      statusUntilMs_(0),
      zeroLongPress_(false),
      learning_(false),
      calibrationRequested_(false),
      calibrating_(false),
      dirty_(false),
      changedMs_(0) {
  makeDefaultSettings(settings_, effects_);
}

void Engine::begin(uint16_t ledCount, const SettingsData& settings, uint32_t nowMs) {
  ledCount_ = ledCount;
  settings_ = settings;
  sanitizeSettings(settings_, effects_);
  effectFrame_.assign(ledCount, kBlack);
  snapshot_.assign(ledCount, kBlack);
  crossfading_ = false;
  layer_ = Layer::Effect;
  powerLevel_ = 0.0f;  // fade in after boot
  lastRenderMs_ = nowMs;
  rendered_ = false;
  lastInputMs_ = nowMs;
  dirty_ = false;
  currentEffect().reset();
}

// ------------------------------------------------------------------ inputs

void Engine::handleKey(const KeyEvent& event, uint32_t nowMs) {
  touch(nowMs);
  const int digit = keyDigit(event.key);

  if (event.phase == KeyPhase::Press) {
    if (event.key == Key::Star) {
      setPower(!poweredOn(), nowMs);
      return;
    }
    if (event.key == Key::Num0) {
      zeroLongPress_ = false;  // decided by hold time, see below
      return;
    }
    if (digit >= 1) {
      if (!poweredOn()) setPower(true, nowMs);
      selectEffect(static_cast<uint8_t>(digit - 1), nowMs);
      return;
    }
    if (!poweredOn()) return;
    if (event.key == Key::Hash) {
      nextVariant(nowMs);
    } else if (event.key == Key::Ok) {
      toggleLayer(nowMs);
    } else if (isArrow(event.key)) {
      handleArrow(event.key, nowMs);
    }
    return;
  }

  if (event.phase == KeyPhase::Hold) {
    if (event.key == Key::Num0) {
      if (!zeroLongPress_ && event.holdMs >= kCalibrationHoldMs) {
        zeroLongPress_ = true;
        requestCalibration(nowMs);
      }
    } else if (isArrow(event.key) && poweredOn() && event.holdMs >= kArrowRepeatDelayMs) {
      handleArrow(event.key, nowMs);
    }
    return;
  }

  // Release.
  if (event.key == Key::Num0) {
    if (!zeroLongPress_) {
      if (!poweredOn()) setPower(true, nowMs);
      selectEffect(9, nowMs);
    }
    zeroLongPress_ = false;
  }
}

void Engine::handleButton(ButtonEvent event, uint32_t nowMs) {
  if (event == ButtonEvent::None) return;
  touch(nowMs);
  switch (event) {
    case ButtonEvent::Click:
      if (!poweredOn()) {
        setPower(true, nowMs);
      } else {
        nextEffect(nowMs);
      }
      break;
    case ButtonEvent::DoubleClick:
      setPower(!poweredOn(), nowMs);
      break;
    case ButtonEvent::LongPress:
      requestCalibration(nowMs);
      break;
    case ButtonEvent::None:
      break;
  }
}

void Engine::handleArrow(Key key, uint32_t nowMs) {
  const int direction = (key == Key::Up || key == Key::Right) ? 1 : -1;
  if (layer_ == Layer::Global) {
    if (key == Key::Up || key == Key::Down) {
      setBrightnessLevel(settings_.brightness + direction, nowMs);
    } else {
      setGlowLevel(settings_.glow + direction, nowMs);
    }
    return;
  }
  stepAxis((key == Key::Left || key == Key::Right) ? Axis::Horizontal : Axis::Vertical, direction, nowMs);
}

// ----------------------------------------------------------------- actions

void Engine::selectEffect(uint8_t index, uint32_t nowMs) {
  if (index >= kEffectCount) return;
  if (index != settings_.effect) {
    startCrossfade(nowMs);
    settings_.effect = index;
    currentEffect().reset();
    changed(nowMs);
  }
  layer_ = Layer::Effect;
  overlay_.showDots(static_cast<uint8_t>(index + 1), kEffectColor, nowMs);
}

void Engine::nextEffect(uint32_t nowMs) {
  selectEffect(static_cast<uint8_t>((settings_.effect + 1) % kEffectCount), nowMs);
}

bool Engine::setVariant(uint8_t variant, uint32_t nowMs) {
  Effect& effect = currentEffect();
  if (variant >= effect.variantCount()) return false;
  EffectSettings& target = settings_.effects[settings_.effect];
  if (variant != target.variant) {
    startCrossfade(nowMs);
    target.variant = variant;
    effect.reset();
    changed(nowMs);
  }
  overlay_.showDots(static_cast<uint8_t>(variant + 1), kVariantColor, nowMs);
  return true;
}

void Engine::nextVariant(uint32_t nowMs) {
  const Effect& effect = currentEffect();
  const uint8_t next = static_cast<uint8_t>((currentEffectSettings().variant + 1) % effect.variantCount());
  setVariant(next, nowMs);
}

bool Engine::setParam(uint8_t index, int value, uint32_t nowMs) {
  const Effect& effect = currentEffect();
  if (index >= effect.paramCount()) return false;
  EffectSettings& target = settings_.effects[settings_.effect];
  const int16_t constrained = constrainParam(effect.param(index), value);
  if (constrained != target.params[index]) {
    target.params[index] = constrained;
    changed(nowMs);
  }
  return true;
}

void Engine::stepAxis(Axis axis, int direction, uint32_t nowMs) {
  const Effect& effect = currentEffect();
  const EffectSettings& current = currentEffectSettings();
  const uint8_t index = effect.axisParam(current.variant, axis);
  if (index >= effect.paramCount()) return;
  const ParamSpec& spec = effect.param(index);
  setParam(index, current.params[index] + direction * spec.step, nowMs);
  const float span = static_cast<float>(spec.max - spec.min);
  const float fraction = span > 0.0f ? static_cast<float>(current.params[index] - spec.min) / span : 1.0f;
  overlay_.showValue(fraction, axis == Axis::Horizontal ? kHorizontalColor : kVerticalColor, nowMs);
}

void Engine::setPower(bool on, uint32_t nowMs) {
  const uint8_t value = on ? 1 : 0;
  if (settings_.poweredOn != value) {
    settings_.poweredOn = value;
    changed(nowMs);
  }
  if (!on) {
    layer_ = Layer::Effect;
    overlay_.clearIndicators();
  }
}

void Engine::setBrightnessLevel(int level, uint32_t nowMs) {
  const uint8_t clamped = static_cast<uint8_t>(clampi(level, 0, kBrightnessLevels - 1));
  if (clamped != settings_.brightness) {
    settings_.brightness = clamped;
    changed(nowMs);
  }
  overlay_.showValue(static_cast<float>(clamped + 1) / kBrightnessLevels, kBrightnessColor, nowMs);
}

void Engine::setGlowLevel(int level, uint32_t nowMs) {
  const uint8_t clamped = static_cast<uint8_t>(clampi(level, 0, kGlowLevels - 1));
  if (clamped != settings_.glow) {
    settings_.glow = clamped;
    changed(nowMs);
  }
  overlay_.showValue(static_cast<float>(clamped) / (kGlowLevels - 1), kGlowColor, nowMs);
}

void Engine::setMicMode(MicMode mode, uint32_t nowMs) {
  const uint8_t value = static_cast<uint8_t>(mode);
  if (value < kMicModeCount && value != settings_.micMode) {
    settings_.micMode = value;
    changed(nowMs);
  }
}

void Engine::toggleLayer(uint32_t nowMs) {
  layer_ = layer_ == Layer::Effect ? Layer::Global : Layer::Effect;
  if (layer_ == Layer::Global) {
    overlay_.showValue(static_cast<float>(settings_.brightness + 1) / kBrightnessLevels, kBrightnessColor, nowMs);
  } else {
    overlay_.clearIndicators();
  }
}

void Engine::requestCalibration(uint32_t nowMs) {
  if (!poweredOn()) setPower(true, nowMs);
  calibrationRequested_ = true;
  calibrating_ = true;
  layer_ = Layer::Effect;
  overlay_.setBusy(true);
}

void Engine::resetSettings(uint32_t nowMs) {
  makeDefaultSettings(settings_, effects_);
  startCrossfade(nowMs);
  currentEffect().reset();
  layer_ = Layer::Effect;
  changed(nowMs);
}

// ------------------------------------------------------ platform feedback

bool Engine::takeCalibrationRequest() {
  const bool requested = calibrationRequested_;
  calibrationRequested_ = false;
  return requested;
}

void Engine::onCalibrationResult(CalibrationStatus status, uint32_t nowMs) {
  calibrating_ = false;
  overlay_.setBusy(false);
  switch (status) {
    case CalibrationStatus::Ok:
      overlay_.showPulses(kGood, 2, nowMs);
      break;
    case CalibrationStatus::TooLoud:
      overlay_.showPulses(kWarning, 3, nowMs);
      break;
    case CalibrationStatus::NoSignal:
      overlay_.showPulses(kFailure, 3, nowMs);
      break;
  }
}

void Engine::onLearnResult(LearnResult result, uint32_t nowMs) {
  touch(nowMs);
  if (result == LearnResult::Duplicate) overlay_.showPulses(kFailure, 1, nowMs);
  if (result == LearnResult::Finished) overlay_.showPulses(kGood, 2, nowMs);
}

// ------------------------------------------------------------------ output

void Engine::render(const AudioFrame& audio, uint32_t nowMs, Canvas& canvas) {
  float dt = rendered_ ? static_cast<float>(nowMs - lastRenderMs_) / 1000.0f : 0.0f;
  dt = clampf(dt, 0.0f, 0.1f);
  lastRenderMs_ = nowMs;
  rendered_ = true;

  const float target = poweredOn() ? 1.0f : 0.0f;
  const float step = dt / kPowerFadeSeconds;
  powerLevel_ = powerLevel_ < target ? minf(powerLevel_ + step, target) : maxf(powerLevel_ - step, target);

  if (layer_ == Layer::Global && nowMs - lastInputMs_ > kLayerTimeoutMs) layer_ = Layer::Effect;

  if (canvas.size() != ledCount_ || ledCount_ == 0) return;
  if (powerLevel_ <= 0.0f && !poweredOn()) {
    canvas.clear();
    return;
  }

  Effect& effect = currentEffect();
  const EffectSettings& current = currentEffectSettings();
  FrameContext context;
  context.nowMs = nowMs;
  context.dt = dt;
  context.variant = current.variant;
  context.params = current.params;
  context.glow = glowForLevel(settings_.glow);
  context.random = &random_;
  effect.render(canvas, audio, context);

  if (crossfading_) {
    const uint32_t elapsed = nowMs - crossfadeStartMs_;
    if (elapsed >= kCrossfadeMs) {
      crossfading_ = false;
    } else {
      const float t = static_cast<float>(elapsed) / static_cast<float>(kCrossfadeMs);
      canvas.blend(snapshot_.data(), canvas.pixels(), t * t * (3.0f - 2.0f * t));
    }
  }
  memcpy(effectFrame_.data(), canvas.pixels(), sizeof(Rgb) * ledCount_);

  overlay_.setLayerMarker(layer_ == Layer::Global);
  overlay_.setMicFault(audio.mic == MicStatus::NoSignal && effect.descriptor().soundReactive);
  overlay_.draw(canvas, nowMs);
}

uint8_t Engine::outputBrightness() const {
  return static_cast<uint8_t>(static_cast<float>(brightnessForLevel(settings_.brightness)) * powerLevel_ + 0.5f);
}

bool Engine::statusLed(uint32_t nowMs) const {
  if (calibrating_) return true;
  if (learning_) return (nowMs / 125) % 2 == 0;
  if (static_cast<int32_t>(statusUntilMs_ - nowMs) > 0) return true;
  return layer_ == Layer::Global && (nowMs / 500) % 2 == 0;
}

bool Engine::takeSaveRequest(uint32_t nowMs) {
  if (!dirty_ || nowMs - changedMs_ < kSaveDelayMs) return false;
  dirty_ = false;
  return true;
}

// ----------------------------------------------------------------- helpers

void Engine::startCrossfade(uint32_t nowMs) {
  if (!rendered_ || effectFrame_.empty()) return;
  snapshot_ = effectFrame_;
  crossfading_ = true;
  crossfadeStartMs_ = nowMs;
}

void Engine::touch(uint32_t nowMs) {
  lastInputMs_ = nowMs;
  statusUntilMs_ = nowMs + kStatusBlinkMs;
}

void Engine::changed(uint32_t nowMs) {
  dirty_ = true;
  changedMs_ = nowMs;
}

}  // namespace spectrum
