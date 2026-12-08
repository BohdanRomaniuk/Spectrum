// A small synthetic piece of dance music for tests and effect previews.
//
// 120 beats per minute, 4/4, 16 seconds (8 bars) in five sections:
//
//   0 - 2 s   intro      chords only, quiet
//   2 - 6 s   groove     kick on every beat, hi-hats on the off-beats, bass
//   6 - 10 s  chorus     adds the snare on beats 2 and 4 and a melody
//  10 - 12 s  break      hi-hats and chords only
//  12 - 16 s  finale     like the chorus, 3 dB louder
//
// Everything is synthesised from sines and filtered noise with a fixed
// random seed, so every run produces exactly the same samples. Room noise
// at -80 dBFS is always present.
#pragma once

#include <math.h>

#include "Signals.h"

namespace test {

class Song {
 public:
  explicit Song(float sampleRate)
      : rate_(sampleRate),
        index_(0),
        noise_(2024u),
        kickPhase_(0.0f),
        kickAge_(10.0f),
        snareAge_(10.0f),
        hatAge_(10.0f),
        hatPrevious_(0.0f),
        snareLow_(0.0f),
        bassPhase_(0.0f),
        melodyPhase_(0.0f) {
    for (int i = 0; i < 3; ++i) padPhase_[i] = 0.0f;
  }

  static float durationSeconds() { return 16.0f; }
  static float beatSeconds() { return 0.5f; }

  // Section boundaries, for the tests.
  static bool hasKick(float t) { return (t >= 2.0f && t < 10.0f) || (t >= 12.0f && t < 16.0f); }
  // Number of kicks that start in [from, to).
  static int kicksBetween(float from, float to) {
    int count = 0;
    for (int beat = 0; beat < 32; ++beat) {
      const float t = static_cast<float>(beat) * beatSeconds();
      if (t >= from && t < to && hasKick(t)) ++count;
    }
    return count;
  }

  float time() const { return static_cast<float>(index_) / rate_; }

  float next() {
    const float t = time();
    const float dt = 1.0f / rate_;
    const long samplesPerBeat = static_cast<long>(beatSeconds() * rate_ + 0.5f);
    const long samplesPerEighth = samplesPerBeat / 2;
    const long beatIndex = index_ / samplesPerBeat;
    const bool onBeat = index_ % samplesPerBeat == 0;
    const bool onOffBeat = index_ % samplesPerBeat == samplesPerEighth;

    const bool intro = t < 2.0f;
    const bool groove = t >= 2.0f && t < 6.0f;
    const bool chorus = (t >= 6.0f && t < 10.0f) || t >= 12.0f;
    const bool brk = t >= 10.0f && t < 12.0f;
    const float sectionGain = t >= 12.0f ? 1.41f : 1.0f;

    // Triggers.
    if (onBeat && hasKick(t)) {
      kickAge_ = 0.0f;
      kickPhase_ = 0.0f;
    }
    if (onBeat && chorus && (beatIndex % 2) == 1) snareAge_ = 0.0f;
    if (onOffBeat && !intro) hatAge_ = 0.0f;

    float sample = 0.0f;

    // Kick: a sine sweeping from about 120 Hz down to 50 Hz.
    if (kickAge_ < 0.6f) {
      const float frequency = 50.0f + 70.0f * expf(-kickAge_ / 0.03f);
      kickPhase_ += kTwoPi * frequency * dt;
      sample += 0.45f * expf(-kickAge_ / 0.16f) * sinf(kickPhase_);
    }

    // Snare: band-limited noise plus a short 190 Hz body.
    if (snareAge_ < 0.4f) {
      const float white = noise_.gaussian();
      snareLow_ += (white - snareLow_) * 0.25f;
      const float body = sinf(kTwoPi * 190.0f * snareAge_) * expf(-snareAge_ / 0.05f);
      sample += 0.2f * expf(-snareAge_ / 0.11f) * (white - snareLow_) + 0.15f * body;
    }

    // Hi-hat: differentiated noise (high frequencies only), very short.
    if (hatAge_ < 0.15f) {
      const float white = noise_.gaussian();
      sample += 0.09f * expf(-hatAge_ / 0.035f) * (white - hatPrevious_);
      hatPrevious_ = white;
    }

    // Bass: one note per beat, A1 C2 D2 E2, with a few harmonics.
    if (groove || chorus) {
      static const float kBassNotes[4] = {55.0f, 65.41f, 73.42f, 82.41f};
      const float frequency = kBassNotes[(beatIndex / 4) % 4];
      const float inBeat = static_cast<float>(index_ % samplesPerBeat) / rate_;
      const float envelope = (1.0f - expf(-inBeat / 0.01f)) * expf(-inBeat / 0.35f);
      bassPhase_ += kTwoPi * frequency * dt;
      if (bassPhase_ > kTwoPi) bassPhase_ -= kTwoPi;
      sample += 0.16f * envelope *
                (sinf(bassPhase_) + 0.5f * sinf(2.0f * bassPhase_) + 0.25f * sinf(3.0f * bassPhase_));
    }

    // Chords: Am F C G, one per bar.
    {
      static const float kChords[4][3] = {
          {220.0f, 261.63f, 329.63f}, {174.61f, 220.0f, 261.63f}, {196.0f, 261.63f, 329.63f},
          {196.0f, 246.94f, 293.66f}};
      const int bar = static_cast<int>(t / (4.0f * beatSeconds()));
      const float* chord = kChords[bar % 4];
      const float level = intro || brk ? 0.03f : 0.025f;
      for (int i = 0; i < 3; ++i) {
        padPhase_[i] += kTwoPi * chord[i] * dt;
        if (padPhase_[i] > kTwoPi) padPhase_[i] -= kTwoPi;
        sample += level * sinf(padPhase_[i]);
      }
    }

    // Melody on the eighths during the chorus.
    if (chorus) {
      static const float kMelody[8] = {880.0f, 1046.5f, 1318.5f, 1046.5f, 987.77f, 1174.7f, 1318.5f, 1568.0f};
      const long eighth = index_ / samplesPerEighth;
      const float inNote = static_cast<float>(index_ % samplesPerEighth) / rate_;
      melodyPhase_ += kTwoPi * kMelody[eighth % 8] * dt;
      if (melodyPhase_ > kTwoPi) melodyPhase_ -= kTwoPi;
      sample += 0.06f * expf(-inNote / 0.12f) * sinf(melodyPhase_);
    }

    sample *= sectionGain;
    sample += noiseSigmaForDb(-80.0f) * noise_.gaussian();

    kickAge_ += dt;
    snareAge_ += dt;
    hatAge_ += dt;
    ++index_;
    return sample;
  }

 private:
  float rate_;
  long index_;
  Noise noise_;
  float kickPhase_;
  float kickAge_;
  float snareAge_;
  float hatAge_;
  float hatPrevious_;
  float snareLow_;
  float bassPhase_;
  float padPhase_[3];
  float melodyPhase_;
};

}  // namespace test
