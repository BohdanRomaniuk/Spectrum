// Tests of the audio path: FFT, analyser and input conditioning.

#include <math.h>
#include <string.h>

#include <vector>

#include "../src/audio/AudioAnalyzer.h"
#include "../src/audio/Fft.h"
#include "../src/audio/InputConditioner.h"
#include "Signals.h"
#include "Song.h"
#include "TestHarness.h"

using namespace spectrum;

namespace {

const float kRate = 22050.0f;

// Runs `seconds` of a signal through the analyser and hands every frame to
// `observe`. `signal` returns one sample per call.
template <typename Signal, typename Observer>
void analyse(AudioAnalyzer& analyzer, float seconds, Signal signal, Observer observe) {
  float hop[kHopSize];
  const int hops = static_cast<int>(seconds / analyzer.hopSeconds() + 0.5f);
  for (int h = 0; h < hops; ++h) {
    float sumSquares = 0.0f;
    for (size_t i = 0; i < kHopSize; ++i) {
      hop[i] = signal();
      sumSquares += hop[i] * hop[i];
    }
    const float rms = sqrtf(sumSquares / static_cast<float>(kHopSize));
    AudioFrame frame;
    analyzer.processHop(hop, rms, rms, MicStatus::Ok, frame);
    observe(frame);
  }
}

// Same, keeping only the last frame.
template <typename Signal>
AudioFrame analyseLast(AudioAnalyzer& analyzer, float seconds, Signal signal) {
  AudioFrame last;
  clearFrame(last);
  analyse(analyzer, seconds, signal, [&](const AudioFrame& frame) { last = frame; });
  return last;
}

size_t argmax(const float* values, size_t count) {
  size_t best = 0;
  for (size_t i = 1; i < count; ++i) {
    if (values[i] > values[best]) best = i;
  }
  return best;
}

float octavesBetween(float a, float b) { return fabsf(logf(a / b) / logf(2.0f)); }

}  // namespace

// --------------------------------------------------------------------- FFT

TEST(fft_matches_direct_dft) {
  const size_t sizes[] = {2, 8, 64, 1024};
  test::Noise noise(5);
  for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); ++s) {
    const size_t n = sizes[s];
    Fft fft;
    CHECK(fft.begin(n));
    std::vector<float> re(n);
    std::vector<float> im(n);
    for (size_t i = 0; i < n; ++i) {
      re[i] = noise.gaussian();
      im[i] = noise.gaussian();
    }
    const std::vector<float> inRe = re;
    const std::vector<float> inIm = im;
    fft.forward(re.data(), im.data());

    double worst = 0.0;
    double scale = 0.0;
    for (size_t k = 0; k < n; ++k) {
      double sumRe = 0.0;
      double sumIm = 0.0;
      for (size_t t = 0; t < n; ++t) {
        const double angle = -2.0 * 3.14159265358979323846 * static_cast<double>((k * t) % n) / static_cast<double>(n);
        const double xr = static_cast<double>(inRe[t]);
        const double xi = static_cast<double>(inIm[t]);
        sumRe += xr * cos(angle) - xi * sin(angle);
        sumIm += xr * sin(angle) + xi * cos(angle);
      }
      const double dr = sumRe - static_cast<double>(re[k]);
      const double di = sumIm - static_cast<double>(im[k]);
      worst = fmax(worst, sqrt(dr * dr + di * di));
      scale = fmax(scale, sqrt(sumRe * sumRe + sumIm * sumIm));
    }
    CHECK(worst <= 2e-5 * scale);
  }
}

TEST(fft_rejects_invalid_sizes) {
  Fft fft;
  CHECK(!fft.begin(0));
  CHECK(!fft.begin(1));
  CHECK(!fft.begin(1000));
  CHECK(fft.begin(4096));
  CHECK_EQ(fft.size(), 4096u);
}

// ---------------------------------------------------------------- analyser

TEST(analyzer_begin_validates_sample_rate) {
  static AudioAnalyzer analyzer;
  CHECK(!analyzer.begin(7999.0f));
  CHECK(!analyzer.begin(-1.0f));
  CHECK(!analyzer.begin(nanf("")));
  CHECK(analyzer.begin(kRate));
  CHECK_NEAR(analyzer.hopSeconds(), 256.0f / kRate, 1e-7f);
}

TEST(analyzer_band_layout_is_monotonic_for_common_rates) {
  static AudioAnalyzer analyzer;
  const float rates[] = {8000.0f, 16000.0f, 22050.0f, 44100.0f, 48000.0f};
  for (size_t r = 0; r < sizeof(rates) / sizeof(rates[0]); ++r) {
    CHECK(analyzer.begin(rates[r]));
    const float first = analyzer.spectrumBandCenterHz(0);
    CHECK(first >= 25.0f && first <= 60.0f);
    for (size_t b = 1; b < kSpectrumBands; ++b) {
      CHECK(analyzer.spectrumBandCenterHz(b) > analyzer.spectrumBandCenterHz(b - 1));
    }
    const float last = analyzer.spectrumBandCenterHz(kSpectrumBands - 1);
    CHECK(last < 0.45f * rates[r] && last < 10500.0f);
    CHECK(analyzer.bands3CenterHz(kLow) < analyzer.bands3CenterHz(kMid));
    CHECK(analyzer.bands3CenterHz(kMid) < analyzer.bands3CenterHz(kHigh));
  }
}

TEST(analyzer_level_is_referenced_to_a_full_scale_sine) {
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  test::Sine full(997.0f, 1.0f, kRate);
  CHECK_NEAR(analyseLast(analyzer, 0.2f, [&]() { return full.next(); }).levelDb, 0.0f, 0.1f);
  test::Sine quiet(997.0f, test::sineAmplitudeForDb(-40.0f), kRate);
  CHECK_NEAR(analyseLast(analyzer, 0.2f, [&]() { return quiet.next(); }).levelDb, -40.0f, 0.1f);
}

TEST(analyzer_tones_land_in_their_bands) {
  static AudioAnalyzer analyzer;
  const float tones[] = {60.0f, 110.0f, 440.0f, 1000.0f, 3150.0f, 7000.0f};
  for (size_t i = 0; i < sizeof(tones) / sizeof(tones[0]); ++i) {
    CHECK(analyzer.begin(kRate));
    test::Sine sine(tones[i], test::sineAmplitudeForDb(-20.0f), kRate);
    const AudioFrame frame = analyseLast(analyzer, 1.0f, [&]() { return sine.next(); });
    const size_t band = argmax(frame.spectrum, kSpectrumBands);
    CHECK(octavesBetween(analyzer.spectrumBandCenterHz(band), tones[i]) < 0.3f);
    CHECK_NEAR(frame.spectrum[band], 1.0f, 0.02f);
    // Far away from the tone the analyser stays dark.
    for (size_t b = 0; b < kSpectrumBands; ++b) {
      if (octavesBetween(analyzer.spectrumBandCenterHz(b), tones[i]) > 1.5f) CHECK(frame.spectrum[b] < 0.05f);
    }
  }
}

TEST(analyzer_three_bands_separate_bass_mid_treble) {
  static AudioAnalyzer analyzer;
  const float tones[3] = {80.0f, 700.0f, 5000.0f};
  for (int band = 0; band < 3; ++band) {
    CHECK(analyzer.begin(kRate));
    test::Sine sine(tones[band], test::sineAmplitudeForDb(-20.0f), kRate);
    const AudioFrame frame = analyseLast(analyzer, 1.0f, [&]() { return sine.next(); });
    for (int other = 0; other < 3; ++other) {
      if (other == band) {
        CHECK(frame.bands3[other] > 0.9f);
      } else {
        CHECK(frame.bands3[other] < 0.1f);
      }
    }
  }
}

TEST(analyzer_digital_silence_is_dark) {
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  int notSilent = 0;
  float brightest = 0.0f;
  analyse(analyzer, 1.0f, []() { return 0.0f; }, [&](const AudioFrame& frame) {
    if (!frame.silent) ++notSilent;
    brightest = maxf(brightest, frame.vu);
    for (size_t b = 0; b < kSpectrumBands; ++b) brightest = maxf(brightest, frame.spectrum[b]);
    for (size_t b = 0; b < kBands3; ++b) brightest = maxf(brightest, frame.bands3[b]);
    for (size_t b = 0; b < kBands5; ++b) brightest = maxf(brightest, frame.bands5[b]);
    brightest = maxf(brightest, frame.onset);
  });
  CHECK_EQ(notSilent, 0);
  CHECK_EQ(brightest, 0.0f);
}

TEST(analyzer_room_noise_below_the_floor_stays_dark) {
  // White noise 5 dB below the default floor: the gate must hold it back.
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  test::Noise noise(77);
  const float sigma = test::noiseSigmaForDb(-80.0f);
  int notSilent = 0;
  int litFrames = 0;
  uint32_t beats = 0;
  analyse(analyzer, 3.0f, [&]() { return sigma * noise.gaussian(); }, [&](const AudioFrame& frame) {
    if (!frame.silent) ++notSilent;
    bool lit = false;
    for (size_t b = 0; b < kSpectrumBands; ++b) lit = lit || frame.spectrum[b] > 0.15f;
    for (size_t b = 0; b < kBands3; ++b) lit = lit || frame.bands3[b] > 0.15f;
    if (lit) ++litFrames;
    beats = frame.beatCount;
  });
  CHECK_EQ(notSilent, 0);
  CHECK(litFrames <= 3);
  CHECK_EQ(beats, 0u);
}

TEST(analyzer_vu_is_relative_to_the_running_average) {
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  test::Sine sine(220.0f, test::sineAmplitudeForDb(-30.0f), kRate);
  AudioFrame frame = analyseLast(analyzer, 6.0f, [&]() { return sine.next(); });
  CHECK(!frame.silent);
  CHECK_NEAR(frame.vu, 1.0f, 0.03f);
  // A sudden step of +6 dB doubles the reading ...
  sine.setAmplitude(test::sineAmplitudeForDb(-24.0f));
  frame = analyseLast(analyzer, 0.06f, [&]() { return sine.next(); });
  CHECK(frame.vu > 1.8f && frame.vu < 2.1f);
  // ... and the meter settles back to 1 as the average catches up.
  frame = analyseLast(analyzer, 10.0f, [&]() { return sine.next(); });
  CHECK_NEAR(frame.vu, 1.0f, 0.03f);
}

TEST(analyzer_stereo_vu_compares_the_channels) {
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  test::Sine sine(300.0f, test::sineAmplitudeForDb(-30.0f), kRate);
  float hop[kHopSize];
  AudioFrame frame;
  for (int h = 0; h < 400; ++h) {
    float sumSquares = 0.0f;
    for (size_t i = 0; i < kHopSize; ++i) {
      hop[i] = sine.next();
      sumSquares += hop[i] * hop[i];
    }
    const float rms = sqrtf(sumSquares / static_cast<float>(kHopSize));
    // Left microphone twice as loud as the right one.
    analyzer.processHop(hop, rms * 4.0f / 3.0f, rms * 2.0f / 3.0f, MicStatus::Ok, frame);
  }
  CHECK_NEAR(frame.vuLeft, 4.0f / 3.0f, 0.05f);
  CHECK_NEAR(frame.vuRight, 2.0f / 3.0f, 0.05f);
}

TEST(analyzer_centroid_follows_the_tonal_balance) {
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  test::Sine bass(120.0f, test::sineAmplitudeForDb(-20.0f), kRate);
  CHECK(analyseLast(analyzer, 2.0f, [&]() { return bass.next(); }).centroid < 0.3f);
  test::Sine treble(6000.0f, test::sineAmplitudeForDb(-20.0f), kRate);
  CHECK(analyseLast(analyzer, 2.0f, [&]() { return treble.next(); }).centroid > 0.7f);
}

TEST(analyzer_counts_the_kicks_of_a_song) {
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  test::Song song(kRate);
  // Beat count at the end of each section.
  uint32_t atIntroEnd = 0;
  uint32_t atChorusEnd = 0;
  uint32_t atBreakEnd = 0;
  uint32_t atEnd = 0;
  analyse(analyzer, test::Song::durationSeconds(), [&]() { return song.next(); }, [&](const AudioFrame& frame) {
    const float t = song.time();
    if (t <= 2.0f) atIntroEnd = frame.beatCount;
    if (t <= 10.0f) atChorusEnd = frame.beatCount;
    if (t <= 12.0f) atBreakEnd = frame.beatCount;
    atEnd = frame.beatCount;
  });
  const int kicksGrooveChorus = test::Song::kicksBetween(2.0f, 10.0f);  // 16
  const int kicksFinale = test::Song::kicksBetween(12.0f, 16.0f);       // 8
  CHECK_EQ(atIntroEnd, 0u);
  CHECK(static_cast<int>(atChorusEnd - atIntroEnd) >= kicksGrooveChorus - 1);
  CHECK(static_cast<int>(atChorusEnd - atIntroEnd) <= kicksGrooveChorus);
  CHECK(atBreakEnd - atChorusEnd <= 1u);  // hi-hats and chords only
  CHECK(static_cast<int>(atEnd - atBreakEnd) >= kicksFinale - 1);
  CHECK(static_cast<int>(atEnd - atBreakEnd) <= kicksFinale);
}

TEST(analyzer_steady_sounds_do_not_produce_beats) {
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  test::Sine hum(60.0f, test::sineAmplitudeForDb(-15.0f), kRate);
  CHECK(analyseLast(analyzer, 8.0f, [&]() { return hum.next(); }).beatCount <= 1u);

  // Loud broadband noise (a vacuum cleaner, applause) fluctuates, but must
  // not be mistaken for a rhythm. White noise: measured 0.15 false beats
  // per second; pink noise, with more energy in the bass: 0.45 per second.
  CHECK(analyzer.begin(kRate));
  test::Noise noise(3);
  const float sigma = test::noiseSigmaForDb(-25.0f);
  const uint32_t white = analyseLast(analyzer, 20.0f, [&]() { return sigma * noise.gaussian(); }).beatCount;
  CHECK(white <= 6u);

  CHECK(analyzer.begin(kRate));
  float b0 = 0.0f;
  float b1 = 0.0f;
  float b2 = 0.0f;
  const uint32_t pink = analyseLast(analyzer, 20.0f, [&]() {
                          // Pink noise from three first-order low-pass sections.
                          const float w = noise.gaussian();
                          b0 = 0.99765f * b0 + w * 0.0990460f;
                          b1 = 0.96300f * b1 + w * 0.2965164f;
                          b2 = 0.57000f * b2 + w * 1.0526913f;
                          return sigma * 0.25f * (b0 + b1 + b2 + w * 0.1848f);
                        }).beatCount;
  CHECK(pink <= 15u);
}

TEST(analyzer_calibration_measures_the_room) {
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  test::Noise noise(11);
  const float sigma = test::noiseSigmaForDb(-70.0f);  // louder than the default floor
  // Before calibration this noise opens the gate.
  CHECK(!analyseLast(analyzer, 1.0f, [&]() { return sigma * noise.gaussian(); }).silent);

  analyzer.startCalibration(1.0f);
  CHECK(analyzer.calibrating());
  CalibrationResult result;
  CHECK(!analyzer.takeCalibrationResult(result));
  analyseLast(analyzer, 1.5f, [&]() { return sigma * noise.gaussian(); });
  CHECK(!analyzer.calibrating());
  CHECK(analyzer.takeCalibrationResult(result));
  CHECK(!analyzer.takeCalibrationResult(result));  // reported once
  CHECK(result.status == CalibrationStatus::Ok);
  CHECK_NEAR(result.profile.levelDb, -70.0f + 3.0f, 0.5f);
  CHECK_EQ(analyzer.noiseProfile().levelDb, result.profile.levelDb);

  // After calibration the same noise is gated.
  int notSilent = 0;
  analyse(analyzer, 3.0f, [&]() { return sigma * noise.gaussian(); },
          [&](const AudioFrame& frame) { notSilent += frame.silent ? 0 : 1; });
  CHECK_EQ(notSilent, 0);
  // reset() forgets the adaptive state, not the calibration.
  analyzer.reset();
  CHECK_EQ(analyzer.noiseProfile().levelDb, result.profile.levelDb);
}

TEST(analyzer_calibration_rejects_music_and_dead_microphones) {
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  const float before = analyzer.noiseProfile().levelDb;
  CalibrationResult result;

  test::Sine music(440.0f, test::sineAmplitudeForDb(-20.0f), kRate);
  analyzer.startCalibration(0.5f);
  analyseLast(analyzer, 1.0f, [&]() { return music.next(); });
  CHECK(analyzer.takeCalibrationResult(result));
  CHECK(result.status == CalibrationStatus::TooLoud);
  CHECK_EQ(analyzer.noiseProfile().levelDb, before);

  analyzer.startCalibration(0.5f);
  analyseLast(analyzer, 1.0f, []() { return 0.0f; });
  CHECK(analyzer.takeCalibrationResult(result));
  CHECK(result.status == CalibrationStatus::NoSignal);
  CHECK_EQ(analyzer.noiseProfile().levelDb, before);
}

TEST(analyzer_calibration_ignores_the_first_moments) {
  // The click of the button (or the last note of the music) right at the
  // start of the measurement must not raise the noise floor.
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  test::Noise noise(4);
  const float quiet = test::noiseSigmaForDb(-85.0f);
  test::Sine click(1000.0f, 0.5f, kRate);
  analyzer.startCalibration(1.0f);
  analyseLast(analyzer, 0.15f, [&]() { return click.next(); });
  analyseLast(analyzer, 1.5f, [&]() { return quiet * noise.gaussian(); });
  CalibrationResult result;
  CHECK(analyzer.takeCalibrationResult(result));
  CHECK(result.status == CalibrationStatus::Ok);
  CHECK_NEAR(result.profile.levelDb, -85.0f + 3.0f, 0.5f);
}

TEST(analyzer_default_noise_profile_scales_with_level) {
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  const NoiseProfile a = analyzer.defaultNoiseProfile(-75.0f);
  const NoiseProfile b = analyzer.defaultNoiseProfile(-60.0f);
  CHECK_NEAR(b.levelDb - a.levelDb, 15.0f, 1e-3f);
  for (size_t i = 0; i < kSpectrumBands; ++i) CHECK_NEAR(b.spectrumDb[i] - a.spectrumDb[i], 15.0f, 0.01f);
  for (size_t i = 0; i < kBands3; ++i) CHECK_NEAR(b.bands3Db[i] - a.bands3Db[i], 15.0f, 0.01f);
  for (size_t i = 0; i < kBands5; ++i) CHECK_NEAR(b.bands5Db[i] - a.bands5Db[i], 15.0f, 0.01f);
  CHECK_NEAR(b.beatDb - a.beatDb, 15.0f, 0.01f);
  // The room-noise model raises the floor of the bass bands.
  CHECK(a.bands5Db[0] > a.bands5Db[1] - 3.0f);
}

TEST(analyzer_frames_carry_sequence_and_mic_status) {
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  float hop[kHopSize];
  memset(hop, 0, sizeof(hop));
  AudioFrame a;
  AudioFrame b;
  analyzer.processHop(hop, 0.0f, 0.0f, MicStatus::Ok, a);
  analyzer.processHop(hop, 0.0f, 0.0f, MicStatus::NoSignal, b);
  CHECK_EQ(b.sequence, a.sequence + 1);
  CHECK(a.mic == MicStatus::Ok);
  CHECK(b.mic == MicStatus::NoSignal);
}

// --------------------------------------------------------- input stage

namespace {

// Feeds blocks of interleaved I2S words built from two sample generators.
template <typename LeftFn, typename RightFn>
void condition(InputConditioner& input, float seconds, LeftFn left, RightFn right, float* lastRmsLeft = nullptr,
               float* lastRmsRight = nullptr, std::vector<float>* monoOut = nullptr) {
  const size_t frames = 256;
  int32_t words[2 * frames];
  float mono[frames];
  const int blocks = static_cast<int>(seconds * kRate / frames + 0.5f);
  for (int k = 0; k < blocks; ++k) {
    for (size_t i = 0; i < frames; ++i) {
      words[2 * i] = left();
      words[2 * i + 1] = right();
    }
    float rmsLeft = 0.0f;
    float rmsRight = 0.0f;
    input.process(words, frames, mono, rmsLeft, rmsRight);
    if (lastRmsLeft != nullptr) *lastRmsLeft = rmsLeft;
    if (lastRmsRight != nullptr) *lastRmsRight = rmsRight;
    if (monoOut != nullptr) monoOut->assign(mono, mono + frames);
  }
}

int32_t silentWord() { return 0; }

}  // namespace

TEST(input_word_format) {
  CHECK_EQ(test::toI2sWord(0.0f), 0);
  CHECK_EQ(static_cast<uint32_t>(test::toI2sWord(1.0f)), 0x7FFFFF00u);
  CHECK_EQ(static_cast<uint32_t>(test::toI2sWord(-1.0f)), 0x80000100u);
}

TEST(input_finds_the_slot_of_a_single_microphone) {
  InputConditioner input;
  input.begin(kRate);
  test::Sine sine(500.0f, test::sineAmplitudeForDb(-30.0f), kRate);
  // Microphone with L/R to 3V3: answers in the right slot only.
  float rmsLeft = 0.0f;
  float rmsRight = 0.0f;
  std::vector<float> mono;
  condition(input, 2.5f, silentWord, [&]() { return test::toI2sWord(sine.next()); }, &rmsLeft, &rmsRight, &mono);
  CHECK_EQ(input.activeSlots(), 2);
  CHECK(input.busActive());
  CHECK_NEAR(rmsRight, test::sineAmplitudeForDb(-30.0f) * 0.7071f, 0.001f);
  CHECK_EQ(rmsLeft, rmsRight);  // one microphone: both readings are the same
  CHECK_NEAR(input.slotLevelDb(1), -30.0f, 0.3f);
  CHECK(input.slotLevelDb(0) < -120.0f);

  // Moving the microphone to the left slot is followed (within seconds:
  // the slot energies are smoothed to avoid flapping).
  condition(input, 2.5f, [&]() { return test::toI2sWord(sine.next()); }, silentWord);
  CHECK_EQ(input.activeSlots(), 1);
}

TEST(input_mixes_two_microphones_with_hysteresis) {
  InputConditioner input;
  input.begin(kRate);
  test::Noise leftNoise(1);
  test::Noise rightNoise(2);
  float leftSigma = test::noiseSigmaForDb(-30.0f);
  float rightSigma = test::noiseSigmaForDb(-30.0f);
  auto left = [&]() { return test::toI2sWord(leftSigma * leftNoise.gaussian()); };
  auto right = [&]() { return test::toI2sWord(rightSigma * rightNoise.gaussian()); };

  condition(input, 2.0f, left, right);
  CHECK_EQ(input.activeSlots(), 3);
  // -13.5 dB lies between the leave (-15 dB) and join (-12 dB) thresholds:
  // an active slot stays in the mix ...
  rightSigma = test::noiseSigmaForDb(-43.5f);
  condition(input, 3.0f, left, right);
  CHECK_EQ(input.activeSlots(), 3);
  // ... drops out well below ...
  rightSigma = test::noiseSigmaForDb(-50.0f);
  condition(input, 3.0f, left, right);
  CHECK_EQ(input.activeSlots(), 1);
  // ... and does not come back at the same in-between level.
  rightSigma = test::noiseSigmaForDb(-43.5f);
  condition(input, 3.0f, left, right);
  CHECK_EQ(input.activeSlots(), 1);
  rightSigma = test::noiseSigmaForDb(-38.0f);
  condition(input, 3.0f, left, right);
  CHECK_EQ(input.activeSlots(), 3);
}

TEST(input_fixed_modes_and_stereo_levels) {
  InputConditioner input;
  input.begin(kRate);
  test::Sine leftSine(400.0f, 0.2f, kRate);
  test::Sine rightSine(400.0f, 0.1f, kRate);
  auto left = [&]() { return test::toI2sWord(leftSine.next()); };
  auto right = [&]() { return test::toI2sWord(rightSine.next()); };

  input.setMode(MicMode::Stereo);
  float rmsLeft = 0.0f;
  float rmsRight = 0.0f;
  condition(input, 0.5f, left, right, &rmsLeft, &rmsRight);
  CHECK_EQ(input.activeSlots(), 3);
  CHECK_NEAR(rmsLeft / rmsRight, 2.0f, 0.02f);

  input.setMode(MicMode::Right);
  condition(input, 0.5f, left, right, &rmsLeft, &rmsRight);
  CHECK_EQ(input.activeSlots(), 2);
  CHECK_NEAR(rmsLeft, 0.1f * 0.7071f, 0.002f);

  input.setMode(MicMode::Left);
  condition(input, 0.5f, left, right, &rmsLeft, &rmsRight);
  CHECK_EQ(input.activeSlots(), 1);
  CHECK_NEAR(rmsLeft, 0.2f * 0.7071f, 0.002f);
  CHECK(micModeName(MicMode::Stereo) != nullptr);
}

TEST(input_removes_the_dc_offset) {
  InputConditioner input;
  input.begin(kRate);
  // Exactly four periods per block, so the mean of one block is zero.
  test::Sine sine(4.0f * kRate / 256.0f, 0.05f, kRate);
  std::vector<float> mono;
  // The INMP441 has no DC offset worth mentioning, but other I2S
  // microphones do; 0.2 of full scale is an extreme case.
  condition(input, 2.0f, [&]() { return test::toI2sWord(0.2f + sine.next()); }, silentWord, nullptr, nullptr,
            &mono);
  float mean = 0.0f;
  float peak = 0.0f;
  for (size_t i = 0; i < mono.size(); ++i) {
    mean += mono[i];
    peak = maxf(peak, fabsf(mono[i]));
  }
  mean /= static_cast<float>(mono.size());
  CHECK(fabsf(mean) < 0.002f);
  CHECK_NEAR(peak, 0.05f, 0.003f);
}

TEST(input_detects_a_dead_bus) {
  InputConditioner input;
  input.begin(kRate);
  condition(input, 0.5f, silentWord, silentWord);
  CHECK(input.busActive());  // not yet: one second of grace
  condition(input, 1.0f, silentWord, silentWord);
  CHECK(!input.busActive());

  // A stuck data line (constant non-zero words) is just as dead.
  InputConditioner stuck;
  stuck.begin(kRate);
  condition(stuck, 1.5f, []() { return static_cast<int32_t>(0x7FFFFF00); }, []() { return -256; });
  CHECK(!stuck.busActive());

  // The first block with real samples revives it.
  test::Noise noise(6);
  condition(input, 0.02f, [&]() { return test::toI2sWord(1e-4f * noise.gaussian()); }, silentWord);
  CHECK(input.busActive());

  // In a fixed mode only the selected slot counts.
  input.setMode(MicMode::Left);
  condition(input, 1.5f, silentWord, [&]() { return test::toI2sWord(1e-4f * noise.gaussian()); });
  CHECK(!input.busActive());
}

TEST(input_and_analyzer_end_to_end) {
  // I2S words -> conditioner -> analyser: the level read at the end matches
  // the level of the tone the microphone received.
  InputConditioner input;
  input.begin(kRate);
  static AudioAnalyzer analyzer;
  CHECK(analyzer.begin(kRate));
  test::Sine sine(1000.0f, test::sineAmplitudeForDb(-26.0f), kRate);  // 94 dB SPL on an INMP441
  int32_t words[2 * kHopSize];
  float mono[kHopSize];
  AudioFrame frame;
  for (int h = 0; h < 100; ++h) {
    for (size_t i = 0; i < kHopSize; ++i) {
      words[2 * i] = test::toI2sWord(sine.next());
      words[2 * i + 1] = 0;
    }
    float rmsLeft = 0.0f;
    float rmsRight = 0.0f;
    input.process(words, kHopSize, mono, rmsLeft, rmsRight);
    analyzer.processHop(mono, rmsLeft, rmsRight, input.busActive() ? MicStatus::Ok : MicStatus::NoSignal, frame);
  }
  CHECK_NEAR(frame.levelDb, -26.0f, 0.2f);
  CHECK(frame.mic == MicStatus::Ok);
  CHECK(frame.bands3[kMid] > 0.9f);
}
