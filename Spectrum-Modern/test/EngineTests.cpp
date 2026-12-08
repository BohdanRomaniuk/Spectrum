// Tests of the device logic: remote and button mapping, settings, power,
// layers, saving and the on-strip feedback.

#include <string.h>

#include <vector>

#include "../src/core/Persist.h"
#include "../src/engine/Engine.h"
#include "FakeStore.h"
#include "TestHarness.h"

using namespace spectrum;

namespace {

// An engine with a strip, a clock and silent audio.
struct Rig {
  explicit Rig(uint16_t length = 30) : engine(effects), pixels(length), canvas(pixels.data(), length), now(1000) {
    effects.begin(length);
    SettingsData settings;
    makeDefaultSettings(settings, effects);
    engine.begin(length, settings, now);
    clearFrame(audio);
  }

  void event(Key key, KeyPhase phase, uint32_t holdMs = 0) {
    KeyEvent e;
    e.key = key;
    e.phase = phase;
    e.holdMs = holdMs;
    engine.handleKey(e, now);
  }
  // A short press, as the remote reports it: press, release 250 ms later.
  void tap(Key key) {
    event(key, KeyPhase::Press);
    advance(250);
    event(key, KeyPhase::Release, 0);
  }
  // A key held for `ms`: a hold event every 108 ms, then the release.
  void hold(Key key, uint32_t ms) {
    event(key, KeyPhase::Press);
    uint32_t held = 0;
    for (uint32_t t = 108; t <= ms; t += 108) {
      advance(108);
      held = t;
      event(key, KeyPhase::Hold, t);
    }
    advance(250);
    event(key, KeyPhase::Release, held);
  }
  void button(ButtonEvent e) { engine.handleButton(e, now); }
  // Renders frames every 10 ms for `ms` milliseconds.
  void advance(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 10) {
      now += 10;
      engine.render(audio, now, canvas);
    }
  }
  int16_t param(uint8_t index) const { return engine.currentEffectSettings().params[index]; }
  // Light output of pixels [from, end).
  long total(size_t from = 0) const {
    long sum = 0;
    for (size_t i = from; i < pixels.size(); ++i) sum += pixels[i].r + pixels[i].g + pixels[i].b;
    return sum;
  }

  EffectList effects;
  Engine engine;
  std::vector<Rgb> pixels;
  Canvas canvas;
  AudioFrame audio;
  uint32_t now;
};

}  // namespace

// ------------------------------------------------------------- settings

TEST(settings_defaults_are_clean) {
  EffectList effects;
  SettingsData settings;
  makeDefaultSettings(settings, effects);
  CHECK(sanitizeSettings(settings, effects));
  CHECK_EQ(settings.effect, 0);
  CHECK_EQ(settings.poweredOn, 1);
  for (uint8_t e = 0; e < kEffectCount; ++e) {
    for (uint8_t p = 0; p < effects.at(e).paramCount(); ++p) {
      CHECK_EQ(settings.effects[e].params[p], effects.at(e).param(p).def);
    }
  }
}

TEST(settings_sanitize_repairs_every_field) {
  EffectList effects;
  SettingsData settings;
  makeDefaultSettings(settings, effects);
  settings.effect = 200;
  settings.poweredOn = 7;
  settings.brightness = 99;
  settings.glow = 50;
  settings.micMode = 9;
  settings.effects[0].variant = 40;
  settings.effects[0].params[0] = 1000;                  // smooth: clamped to 10
  settings.effects[8].params[1] = 40;                    // spectrum hue wraps: 40 -> 8
  settings.effects[3].params[kMaxParams - 1] = 12;       // unused slot: cleared
  CHECK(!sanitizeSettings(settings, effects));
  CHECK_EQ(settings.effect, 0);
  CHECK_EQ(settings.poweredOn, 1);
  CHECK(settings.brightness < kBrightnessLevels);
  CHECK(settings.glow < kGlowLevels);
  CHECK(settings.micMode < kMicModeCount);
  CHECK_EQ(settings.effects[0].variant, 0);
  CHECK_EQ(settings.effects[0].params[0], 10);
  CHECK_EQ(settings.effects[8].params[1], 8);
  CHECK_EQ(settings.effects[3].params[kMaxParams - 1], 0);
  CHECK(sanitizeSettings(settings, effects));  // now clean
}

TEST(settings_parameter_constraints) {
  const ParamSpec plain = {"x", 1, 10, 1, 5, false};
  const ParamSpec circular = {"hue", 0, 31, 1, 0, true};
  CHECK_EQ(constrainParam(plain, 0), 1);
  CHECK_EQ(constrainParam(plain, 11), 10);
  CHECK_EQ(constrainParam(plain, 7), 7);
  CHECK_EQ(constrainParam(circular, -1), 31);
  CHECK_EQ(constrainParam(circular, 32), 0);
  CHECK_EQ(constrainParam(circular, -33), 31);
  CHECK_EQ(constrainParam(circular, 100), 4);
}

TEST(settings_brightness_and_glow_tables) {
  for (uint8_t level = 1; level < kBrightnessLevels; ++level) {
    CHECK(brightnessForLevel(level) > brightnessForLevel(static_cast<uint8_t>(level - 1)));
  }
  CHECK_EQ(brightnessForLevel(kBrightnessLevels - 1), 255);
  CHECK_EQ(brightnessForLevel(200), 255);
  CHECK_EQ(glowForLevel(0), 0.0f);
  for (uint8_t level = 1; level < kGlowLevels; ++level) {
    CHECK(glowForLevel(level) > glowForLevel(static_cast<uint8_t>(level - 1)));
  }
  CHECK(glowForLevel(kGlowLevels - 1) < 0.3f);  // a background, never a light source
}

TEST(settings_survive_a_record_round_trip) {
  EffectList effects;
  SettingsData settings;
  makeDefaultSettings(settings, effects);
  settings.effect = 6;
  settings.brightness = 3;
  settings.effects[6].variant = 2;
  settings.effects[6].params[3] = 9;
  test::FakeStore store;
  CHECK(sizeof(SettingsData) <= kMaxRecordPayload);
  CHECK(saveRecord(store, "settings", kSettingsMagic, kSettingsVersion, &settings, sizeof(settings)));
  SettingsData loaded;
  memset(&loaded, 0, sizeof(loaded));
  CHECK(loadRecord(store, "settings", kSettingsMagic, kSettingsVersion, &loaded, sizeof(loaded)));
  CHECK(memcmp(&settings, &loaded, sizeof(settings)) == 0);
}

// ---------------------------------------------------------------- remote

TEST(engine_digits_select_effects) {
  Rig rig;
  rig.tap(Key::Num3);
  CHECK_EQ(rig.engine.effectIndex(), 2);
  rig.tap(Key::Num9);
  CHECK_EQ(rig.engine.effectIndex(), 8);
  rig.tap(Key::Num1);
  CHECK_EQ(rig.engine.effectIndex(), 0);
}

TEST(engine_zero_short_press_selects_effect_ten) {
  Rig rig;
  rig.event(Key::Num0, KeyPhase::Press);
  CHECK_EQ(rig.engine.effectIndex(), 0);  // decided on release
  rig.advance(250);
  rig.event(Key::Num0, KeyPhase::Release, 0);
  CHECK_EQ(rig.engine.effectIndex(), 9);
  CHECK(!rig.engine.takeCalibrationRequest());
}

TEST(engine_zero_long_press_starts_calibration) {
  Rig rig;
  rig.tap(Key::Num4);
  rig.hold(Key::Num0, 1700);
  CHECK_EQ(rig.engine.effectIndex(), 3);  // unchanged
  CHECK(rig.engine.calibrating());
  CHECK(rig.engine.takeCalibrationRequest());
  CHECK(!rig.engine.takeCalibrationRequest());  // once
  CHECK(rig.engine.statusLed(rig.now));
  rig.engine.onCalibrationResult(CalibrationStatus::Ok, rig.now);
  CHECK(!rig.engine.calibrating());
}

TEST(engine_star_switches_the_power) {
  Rig rig;
  rig.advance(1000);
  const uint8_t full = brightnessForLevel(rig.engine.settings().brightness);
  CHECK_EQ(rig.engine.outputBrightness(), full);
  rig.tap(Key::Star);
  CHECK(!rig.engine.poweredOn());
  rig.advance(600);  // the light fades out within half a second
  CHECK_EQ(rig.engine.outputBrightness(), 0);
  CHECK_EQ(rig.total(), 0);
  rig.tap(Key::Star);
  CHECK(rig.engine.poweredOn());
  rig.advance(600);
  CHECK_EQ(rig.engine.outputBrightness(), full);
}

TEST(engine_keys_while_off) {
  Rig rig;
  rig.tap(Key::Star);
  const SettingsData before = rig.engine.settings();
  rig.tap(Key::Hash);
  rig.tap(Key::Up);
  rig.tap(Key::Right);
  rig.tap(Key::Ok);
  CHECK(memcmp(&before, &rig.engine.settings(), sizeof(before)) == 0);
  CHECK(rig.engine.layer() == Layer::Effect);
  // A digit switches on and selects in one step.
  rig.tap(Key::Num5);
  CHECK(rig.engine.poweredOn());
  CHECK_EQ(rig.engine.effectIndex(), 4);
}

TEST(engine_hash_cycles_through_the_variants) {
  Rig rig;
  const uint8_t variants = rig.engine.currentEffect().variantCount();
  for (uint8_t i = 1; i <= variants; ++i) {
    rig.tap(Key::Hash);
    CHECK_EQ(rig.engine.currentEffectSettings().variant, i % variants);
  }
}

TEST(engine_arrows_change_the_effect_parameters) {
  Rig rig;  // effect 1 (vu): left/right = smooth, up/down = gain
  const int16_t smooth = rig.param(0);
  const int16_t gain = rig.param(1);
  rig.tap(Key::Right);
  CHECK_EQ(rig.param(0), smooth + 1);
  rig.tap(Key::Left);
  rig.tap(Key::Left);
  CHECK_EQ(rig.param(0), smooth - 1);
  rig.tap(Key::Up);
  CHECK_EQ(rig.param(1), gain + 1);
  for (int i = 0; i < 20; ++i) rig.tap(Key::Up);
  CHECK_EQ(rig.param(1), rig.engine.currentEffect().param(1).max);  // stops at the end

  // Each effect keeps its own settings.
  rig.tap(Key::Num2);
  CHECK_EQ(rig.param(1), rig.engine.currentEffect().param(1).def);
  rig.tap(Key::Num1);
  CHECK_EQ(rig.param(1), rig.engine.currentEffect().param(1).max);
}

TEST(engine_hue_parameters_wrap_around) {
  Rig rig;
  rig.tap(Key::Num9);  // spectrum: up/down = hue (0..31, wraps)
  CHECK_EQ(rig.param(1), 0);
  rig.tap(Key::Down);
  CHECK_EQ(rig.param(1), 31);
  rig.tap(Key::Up);
  CHECK_EQ(rig.param(1), 0);
}

TEST(engine_variant_selects_the_parameters_on_the_arrows) {
  Rig rig;
  rig.tap(Key::Num7);  // ambient: solid uses hue/sat, fade cycle/sat, rainbow flow/density
  rig.tap(Key::Right);
  CHECK_EQ(rig.param(0), rig.engine.currentEffect().param(0).def + 1);
  rig.tap(Key::Hash);
  rig.tap(Key::Hash);  // rainbow
  rig.tap(Key::Up);
  CHECK_EQ(rig.param(4), rig.engine.currentEffect().param(4).def + 1);
  rig.tap(Key::Right);
  CHECK_EQ(rig.param(3), rig.engine.currentEffect().param(3).def + 1);
}

TEST(engine_holding_an_arrow_repeats_after_a_delay) {
  Rig rig;
  rig.engine.setParam(0, 1, rig.now);
  // Held for 1 s: the press, then a repeat for every hold event from 300 ms.
  rig.hold(Key::Right, 1000);
  CHECK_EQ(rig.param(0), 1 + 1 + 7);
}

TEST(engine_global_layer_controls_brightness_and_glow) {
  Rig rig;
  const SettingsData before = rig.engine.settings();
  rig.tap(Key::Ok);
  CHECK(rig.engine.layer() == Layer::Global);
  rig.tap(Key::Up);
  rig.tap(Key::Right);
  CHECK_EQ(rig.engine.settings().brightness, before.brightness + 1);
  CHECK_EQ(rig.engine.settings().glow, before.glow + 1);
  CHECK(memcmp(&before.effects, &rig.engine.settings().effects, sizeof(before.effects)) == 0);
  for (int i = 0; i < 20; ++i) rig.tap(Key::Down);
  CHECK_EQ(rig.engine.settings().brightness, 0);  // the light never switches off this way
  rig.tap(Key::Ok);
  CHECK(rig.engine.layer() == Layer::Effect);
}

TEST(engine_global_layer_times_out) {
  Rig rig;
  rig.tap(Key::Ok);
  rig.advance(9000);
  CHECK(rig.engine.layer() == Layer::Global);
  rig.advance(1500);
  CHECK(rig.engine.layer() == Layer::Effect);
  // Selecting an effect also returns to the effect layer.
  rig.tap(Key::Ok);
  rig.tap(Key::Num6);
  CHECK(rig.engine.layer() == Layer::Effect);
}

// ---------------------------------------------------------------- button

TEST(engine_button_gestures) {
  Rig rig;
  rig.button(ButtonEvent::Click);
  CHECK_EQ(rig.engine.effectIndex(), 1);
  for (int i = 0; i < 10; ++i) rig.button(ButtonEvent::Click);
  CHECK_EQ(rig.engine.effectIndex(), 1);  // wraps after effect 10
  rig.button(ButtonEvent::DoubleClick);
  CHECK(!rig.engine.poweredOn());
  rig.button(ButtonEvent::Click);  // a click while off only switches on
  CHECK(rig.engine.poweredOn());
  CHECK_EQ(rig.engine.effectIndex(), 1);
  rig.button(ButtonEvent::LongPress);
  CHECK(rig.engine.takeCalibrationRequest());
  rig.button(ButtonEvent::None);
}

// ------------------------------------------------------------- saving

TEST(engine_saves_after_changes_settle) {
  Rig rig;
  CHECK(!rig.engine.dirty());
  rig.event(Key::Num5, KeyPhase::Press);
  CHECK(rig.engine.dirty());
  CHECK(!rig.engine.takeSaveRequest(rig.now + 4000));
  rig.advance(3000);
  rig.event(Key::Hash, KeyPhase::Press);  // another change restarts the delay
  const uint32_t changedAt = rig.now;
  CHECK(!rig.engine.takeSaveRequest(changedAt + 4999));
  CHECK(rig.engine.takeSaveRequest(changedAt + 5000));
  CHECK(!rig.engine.takeSaveRequest(changedAt + 9000));  // only once
  CHECK(!rig.engine.dirty());
  rig.tap(Key::Num5);  // already selected: nothing changes
  CHECK(!rig.engine.dirty());
}

TEST(engine_begin_sanitizes_and_reset_restores_defaults) {
  EffectList effects;
  effects.begin(20);
  Engine engine(effects);
  SettingsData settings;
  makeDefaultSettings(settings, effects);
  settings.effect = 99;
  settings.brightness = 77;
  engine.begin(20, settings, 0);
  CHECK_EQ(engine.effectIndex(), 0);
  CHECK(engine.settings().brightness < kBrightnessLevels);

  engine.setBrightnessLevel(1, 10);
  engine.selectEffect(4, 10);
  engine.resetSettings(20);
  SettingsData defaults;
  makeDefaultSettings(defaults, effects);
  CHECK(memcmp(&defaults, &engine.settings(), sizeof(defaults)) == 0);
  CHECK(engine.dirty());
}

// ----------------------------------------------------------- rendering

TEST(engine_crossfades_between_effects) {
  // Measured on the second half of the strip, away from the indicators.
  Rig rig;
  rig.tap(Key::Num7);  // ambient: a bright, steady colour
  rig.advance(1000);
  const long bright = rig.total(15);
  rig.tap(Key::Num3);  // stripes5 in silence: only the background glow
  rig.advance(1000);
  const long dark = rig.total(15);
  CHECK(bright > 10 * dark);

  rig.event(Key::Num7, KeyPhase::Press);
  rig.advance(150);
  const long during = rig.total(15);
  rig.advance(400);
  const long after = rig.total(15);
  CHECK(during > dark && during < bright);
  CHECK_NEAR(static_cast<double>(after), static_cast<double>(bright), static_cast<double>(bright) * 0.1);
}

TEST(engine_shows_feedback_on_the_strip) {
  Rig rig;
  rig.advance(2000);
  // Selecting effect 4 shows four dots at the start of the strip.
  rig.event(Key::Num4, KeyPhase::Press);
  rig.advance(20);
  CHECK(rig.pixels[0] == kWhite && rig.pixels[2] == kWhite && rig.pixels[4] == kWhite && rig.pixels[6] == kWhite);
  CHECK(rig.pixels[1] == kBlack && rig.pixels[5] == kBlack);
  rig.advance(2000);  // the indicator fades away
  CHECK(rig.pixels[0] != kWhite);

  // Calibration covers the strip until the result arrives.
  rig.engine.requestCalibration(rig.now);
  rig.advance(500);
  for (size_t i = 0; i < rig.pixels.size(); ++i) CHECK(rig.pixels[i].b > 0 && rig.pixels[i].r == 0);
  rig.engine.onCalibrationResult(CalibrationStatus::TooLoud, rig.now);
  rig.advance(200);
  CHECK(rig.pixels[10].r > rig.pixels[10].b);  // orange pulses
}

TEST(engine_reports_a_silent_microphone) {
  Rig rig;
  rig.audio.mic = MicStatus::NoSignal;
  bool red = false;
  for (int i = 0; i < 120; ++i) {
    rig.advance(10);
    red = red || (rig.pixels[0].r == 255 && rig.pixels[0].g == 0);
  }
  CHECK(red);
  // The ambient light does not use the microphone: no warning there.
  rig.tap(Key::Num7);
  rig.advance(2000);
  bool warned = false;
  const Rgb steady = rig.pixels[1];
  for (int i = 0; i < 120; ++i) {
    rig.advance(10);
    warned = warned || rig.pixels[0] != steady;
  }
  CHECK(!warned);
}

TEST(engine_learning_progress_and_status_led) {
  Rig rig;
  rig.engine.setLearning(true, 3);
  rig.advance(20);
  CHECK(rig.pixels[0] != kBlack && rig.pixels[2] != kBlack);
  CHECK(rig.pixels[20] == kBlack);
  bool on = false;
  bool off = false;
  for (uint32_t t = 0; t < 500; t += 10) {
    on = on || rig.engine.statusLed(rig.now + t);
    off = off || !rig.engine.statusLed(rig.now + t);
  }
  CHECK(on && off);  // blinks while learning
  rig.engine.onLearnResult(LearnResult::Finished, rig.now);
  rig.engine.setLearning(false, 0);
  rig.advance(100);
  CHECK(rig.pixels[15].g > rig.pixels[15].r);  // green pulses
  // Any key lights the status LED briefly.
  rig.advance(3000);
  rig.event(Key::Up, KeyPhase::Press);
  CHECK(rig.engine.statusLed(rig.now + 10));
  CHECK(!rig.engine.statusLed(rig.now + 200));
}

TEST(engine_ignores_a_canvas_of_the_wrong_size) {
  Rig rig(30);
  std::vector<Rgb> other(12, makeRgb(5, 5, 5));
  Canvas small(other.data(), 12);
  rig.engine.render(rig.audio, rig.now + 10, small);
  for (size_t i = 0; i < other.size(); ++i) CHECK(other[i] == makeRgb(5, 5, 5));
}
