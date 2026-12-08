// Turns microphone samples into the features the light effects react to.
//
// Pipeline for every hop of kHopSize samples:
//   1. sliding Hann-windowed FFT (kFftSize points, 75 % overlap);
//   2. power is summed into log-spaced analyser bands, three classic bands
//      (low / mid / high) and five finer bands;
//   3. each value is converted to dB, gated against the calibrated noise floor
//      and normalised by an automatic gain control (instant attack, slow
//      release), so quiet and loud music both use the full light range;
//   4. loudness for the VU meters is the RMS level relative to its own slow
//      running average;
//   5. beats are detected from the rise of the bass energy above its recent
//      level; a rise counts when it is large in absolute terms and large
//      compared with the typical rises of the last seconds.
//
// The class is plain C++ without platform dependencies; it runs on the ESP32
// audio task and in the host unit tests. All buffers are members, so one
// instance needs about 25 KB and should be allocated statically.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "AudioFrame.h"
#include "Fft.h"

namespace spectrum {

class AudioAnalyzer {
 public:
  AudioAnalyzer();

  // Prepares the window, band layout and default noise floor and resets all
  // adaptive state. Returns false for sample rates below 8 kHz.
  bool begin(float sampleRate);
  float sampleRate() const { return sampleRate_; }
  float hopSeconds() const { return hopSeconds_; }

  // Forgets the adaptive state (gain references, averages, beat statistics)
  // but keeps the band layout and the noise profile.
  void reset();

  // Analyses one hop. `samples` holds kHopSize mono samples in [-1, 1] with
  // the DC offset removed; rmsLeft/rmsRight are the RMS values of the same hop
  // for the left and right microphone (equal when only one is fitted); `mic`
  // is the bus status reported by the input stage.
  void processHop(const float* samples, float rmsLeft, float rmsRight, MicStatus mic, AudioFrame& out);

  void setNoiseProfile(const NoiseProfile& profile) { noise_ = profile; }
  const NoiseProfile& noiseProfile() const { return noise_; }
  // Conservative noise floor used until the first calibration: white noise at
  // `levelDb` dBFS plus the low-frequency excess typical for rooms.
  NoiseProfile defaultNoiseProfile(float levelDb = -75.0f) const;

  // Measures the room noise for `seconds` (music must be paused meanwhile).
  void startCalibration(float seconds);
  void cancelCalibration() { calibrating_ = false; }
  bool calibrating() const { return calibrating_; }
  // Returns true once per finished calibration. On success the new profile is
  // already active; on failure the previous profile stays in use.
  bool takeCalibrationResult(CalibrationResult& out);

  float spectrumBandCenterHz(size_t band) const;
  float bands3CenterHz(size_t band) const;

 private:
  struct BinRange {
    uint16_t first;  // first FFT bin (inclusive)
    uint16_t last;   // last FFT bin (exclusive)
  };

  BinRange rangeForFrequencies(float lowHz, float highHz) const;
  float sumPower(const BinRange& range) const;
  float rangeCenterHz(const BinRange& range) const;
  float noiseInRange(const BinRange& range, float variance) const;
  void accumulateCalibration(float meanSquare, const float* spectrumPower, const float* power3,
                             const float* power5, float beatPower);
  void finishCalibration();

  float sampleRate_;
  float hopSeconds_;
  float binHz_;
  float powerScale_;
  Fft fft_;

  float window_[kFftSize];
  float history_[kFftSize];
  float re_[kFftSize];
  float im_[kFftSize];
  float power_[kFftSize / 2];

  BinRange spectrumRanges_[kSpectrumBands];
  float spectrumTiltDb_[kSpectrumBands];
  BinRange ranges3_[kBands3];
  BinRange ranges5_[kBands5];
  BinRange beatRange_;

  NoiseProfile noise_;

  // Automatic gain control references (dB).
  float spectrumReference_;
  float reference3_[kBands3];
  float reference5_[kBands5];

  // Loudness.
  bool vuPrimed_;
  float vuAverage_;
  float vuChannelAverage_;

  // Beat detection and spectral balance.
  uint32_t beatWarmup_;
  float previousBeatPower_;
  float beatBaseline_;
  float fluxMean_;
  float fluxVariance_;
  float sinceBeat_;
  uint32_t beatCount_;
  float centroid_;

  uint32_t sequence_;

  // Calibration.
  bool calibrating_;
  uint32_t calibrationSkip_;
  uint32_t calibrationHops_;
  uint32_t calibrationTarget_;
  float calibrationLevel_;
  float calibrationSpectrum_[kSpectrumBands];
  float calibration3_[kBands3];
  float calibration5_[kBands5];
  float calibrationBeat_;
  bool resultReady_;
  CalibrationResult result_;
};

}  // namespace spectrum
