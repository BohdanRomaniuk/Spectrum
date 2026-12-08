// Results of one analysis step, handed from the audio task to the renderer.
//
// The structure is plain data (trivially copyable) so it can travel through a
// FreeRTOS queue by value.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace spectrum {

// Analysis geometry. With the default 22.05 kHz sample rate a 1024 point FFT
// gives 21.5 Hz resolution (good bass detail) and a hop of 256 samples gives a
// new frame every 11.6 ms (~86 frames per second).
const size_t kFftSize = 1024;
const size_t kHopSize = 256;
const size_t kSpectrumBands = 32;  // log-spaced bands shown by the analyser effect
const size_t kBands3 = 3;          // low / mid / high (classic three-channel colour organ)
const size_t kBands5 = 5;          // sub-bass / bass / mid / presence / brilliance

enum Band3Index { kLow = 0, kMid = 1, kHigh = 2 };

enum class MicStatus : uint8_t {
  Ok = 0,        // samples are arriving and contain a signal
  NoSignal = 1,  // the I2S bus delivers only zeros: check wiring / L-R pin
};

struct AudioFrame {
  uint32_t sequence;        // increments with every analysis frame

  // Loudness relative to the recent average (1.0 = typical level of the last
  // few seconds, 2.0 = twice as loud). 0 while the input is below the noise gate.
  float vu;
  float vuLeft;
  float vuRight;
  float levelDb;            // absolute RMS level in dBFS (diagnostics)

  // Band energies normalised to 0..1 by an automatic gain control.
  float bands3[kBands3];
  float bands5[kBands5];
  float spectrum[kSpectrumBands];

  float onset;              // bass onset strength (z-score, 0 = nothing new)
  float centroid;           // spectral balance, 0 = all bass, 1 = all treble
  uint32_t beatCount;       // increments on every detected beat
  bool silent;              // input is below the calibrated noise floor
  MicStatus mic;
};

// A frame describing silence; used before the first real frame arrives.
void clearFrame(AudioFrame& frame);

// Calibrated noise floor. Values are stored in dB in the same units the
// analyser produces, so the calibration can be persisted and reloaded as is.
struct NoiseProfile {
  float levelDb;                      // broadband RMS level (dBFS)
  float spectrumDb[kSpectrumBands];   // power per analyser band
  float bands3Db[kBands3];
  float bands5Db[kBands5];
  float beatDb;                       // power in the beat-detection band
};

enum class CalibrationStatus : uint8_t {
  Ok = 0,
  TooLoud = 1,   // the room was not quiet; the old calibration is kept
  NoSignal = 2,  // only digital silence was received: microphone problem
};

struct CalibrationResult {
  CalibrationStatus status;
  NoiseProfile profile;
};

}  // namespace spectrum
