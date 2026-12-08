#include "AudioAnalyzer.h"

#include <string.h>

#include <cmath>

#include "../core/MathUtil.h"

namespace spectrum {

void clearFrame(AudioFrame& frame) {
  memset(&frame, 0, sizeof(frame));
  frame.centroid = 0.5f;
  frame.silent = true;
  frame.mic = MicStatus::Ok;
}

namespace {

// Noise gate: a band must exceed its calibrated floor by this much to count.
const float kGateDb = 3.0f;
// The gain control never stretches less than this range above the gate, so a
// signal that barely clears the noise floor is shown dim rather than at full
// brightness.
const float kMinSpanDb = 18.0f;
// Analyser: one shared reference keeps the shape of the spectrum.
const float kSpectrumRangeDb = 36.0f;
const float kSpectrumReleaseDbPerSec = 4.0f;
// Three and five bands: one reference per band, so every colour channel
// reacts to its own dynamics, as in a classic colour organ.
const float kBandRangeDb = 20.0f;
const float kBandReleaseDbPerSec = 6.0f;
const float kReferenceFloorDb = -120.0f;

// Music loses energy towards high frequencies; tilting the analyser bands by
// +3 dB per octave (around 1 kHz) gives a visually balanced display.
const float kTiltDbPerOctave = 3.0f;
const float kTiltMinDb = -6.0f;
const float kTiltMaxDb = 9.0f;
const float kSpectrumLowHz = 40.0f;
const float kSpectrumHighHz = 10000.0f;

const float kVuAverageTau = 2.0f;
const float kVuMax = 8.0f;

// Beat detection on the kick-drum region. A beat is a rise of the bass
// level above its level of the last ~80 ms that is both large in absolute
// terms (kBeatMinRiseDb) and large compared with the rises of the last
// seconds (kBeatZ standard deviations).
const float kBeatLowHz = 40.0f;
const float kBeatHighHz = 150.0f;
const float kBeatBaselineTau = 0.08f;
const float kBeatStatsTau = 1.5f;
const float kBeatMinSd = 0.75f;
const float kBeatZ = 2.0f;
// Rises larger than mean + 3 sd enter the statistics clipped, so a single
// huge onset (music starting after silence) cannot blind the detector for
// the following beats.
const float kBeatClipSd = 3.0f;
// Broadband noise makes the bass level of one hop fluctuate by a few dB;
// 6 dB is exceeded by noise in fewer than 0.2 % of the hops.
const float kBeatMinRiseDb = 6.0f;
// The noise-floor power is added before taking the logarithm (twice the
// floor), which flattens the random fluctuations of a band that carries
// little more than noise without changing loud levels.
const float kBeatFloorFold = 2.0f;
// The bass must exceed its noise floor by this much to produce a beat.
const float kBeatAudibleDb = 6.0f;
const float kBeatRefractory = 0.18f;
// Hops until the analysis window is filled after a reset; before that the
// spectrum contains the edge of the empty window instead of sound.
const uint32_t kWarmupHops = kFftSize / kHopSize;

const float kCentroidTau = 0.15f;

const float kCalibrationSettleSec = 0.25f;
const float kCalibrationMarginDb = 3.0f;
// A calibration louder than this (about 70 dB SPL for an INMP441) means that
// music or speech was present.
const float kCalibrationTooLoudDb = -50.0f;
// Quieter than any real microphone: the bus delivers digital silence.
const float kCalibrationNoSignalDb = -125.0f;

// Room-noise model for the default profile: +6 dB per octave below 200 Hz,
// at most +12 dB (ventilation, traffic and mains hum live down there).
const float kRoomNoiseCornerHz = 200.0f;
const float kRoomNoiseMaxBoostDb = 12.0f;

const float kInvSqrt2 = 0.70710678f;

int roundToInt(float x) { return static_cast<int>(x >= 0.0f ? x + 0.5f : x - 0.5f); }

float logBase2(float x) { return std::log(x) * 1.44269504f; }

float dbToPower(float db) { return std::pow(10.0f, db / 10.0f); }

// Maps a dB value into 0..1 using an adaptive reference.
//   db        current band level
//   noiseDb   calibrated noise floor of the band
//   reference adaptive peak reference, updated in place
float normaliseBand(float db, float noiseDb, float& reference, float dt, float rangeDb, float releaseDbPerSec) {
  const float gate = noiseDb + kGateDb;
  const float released = reference - releaseDbPerSec * dt;
  reference = db >= gate ? maxf(db, released) : released;
  reference = maxf(reference, kReferenceFloorDb);
  const float top = maxf(reference, gate + kMinSpanDb);
  const float bottom = maxf(top - rangeDb, gate);
  return clamp01((db - bottom) / (top - bottom));
}

}  // namespace

AudioAnalyzer::AudioAnalyzer()
    : sampleRate_(0.0f),
      hopSeconds_(0.0f),
      binHz_(0.0f),
      powerScale_(0.0f),
      beatRange_(),
      spectrumReference_(kReferenceFloorDb),
      vuPrimed_(false),
      vuAverage_(0.0f),
      vuChannelAverage_(0.0f),
      beatWarmup_(kWarmupHops),
      previousBeatPower_(0.0f),
      beatBaseline_(0.0f),
      fluxMean_(0.0f),
      fluxVariance_(1.0f),
      sinceBeat_(0.0f),
      beatCount_(0),
      centroid_(0.5f),
      sequence_(0),
      calibrating_(false),
      calibrationSkip_(0),
      calibrationHops_(0),
      calibrationTarget_(0),
      calibrationLevel_(0.0f),
      calibrationBeat_(0.0f),
      resultReady_(false) {
  memset(window_, 0, sizeof(window_));
  memset(history_, 0, sizeof(history_));
  memset(re_, 0, sizeof(re_));
  memset(im_, 0, sizeof(im_));
  memset(power_, 0, sizeof(power_));
  memset(spectrumRanges_, 0, sizeof(spectrumRanges_));
  memset(spectrumTiltDb_, 0, sizeof(spectrumTiltDb_));
  memset(ranges3_, 0, sizeof(ranges3_));
  memset(ranges5_, 0, sizeof(ranges5_));
  memset(&noise_, 0, sizeof(noise_));
  memset(&result_, 0, sizeof(result_));
  memset(calibrationSpectrum_, 0, sizeof(calibrationSpectrum_));
  memset(calibration3_, 0, sizeof(calibration3_));
  memset(calibration5_, 0, sizeof(calibration5_));
  for (size_t b = 0; b < kBands3; ++b) reference3_[b] = kReferenceFloorDb;
  for (size_t b = 0; b < kBands5; ++b) reference5_[b] = kReferenceFloorDb;
}

bool AudioAnalyzer::begin(float sampleRate) {
  if (!(sampleRate >= 8000.0f) || !fft_.begin(kFftSize)) return false;
  sampleRate_ = sampleRate;
  hopSeconds_ = static_cast<float>(kHopSize) / sampleRate;
  binHz_ = sampleRate / static_cast<float>(kFftSize);

  // Periodic Hann window. With power = |X|^2 * 4 / (N * sum(w^2)) a sine of
  // amplitude A sums to A^2 over its bins, so a full-scale sine reads 0 dB and
  // the band powers are directly comparable with the RMS level in dBFS.
  float windowEnergy = 0.0f;
  for (size_t i = 0; i < kFftSize; ++i) {
    const float w = 0.5f - 0.5f * std::cos(2.0f * kPi * static_cast<float>(i) / static_cast<float>(kFftSize));
    window_[i] = w;
    windowEnergy += w * w;
  }
  powerScale_ = 4.0f / (static_cast<float>(kFftSize) * windowEnergy);

  // Analyser bands: logarithmic spacing, recomputed after every band so that
  // the low end, where one FFT bin is wider than a log step, gets exactly one
  // bin per band and the remaining bands share the rest evenly.
  const int maxBin = static_cast<int>(kFftSize / 2);
  const float topHz = minf(kSpectrumHighHz, 0.9f * 0.5f * sampleRate);
  int current = clampi(roundToInt(kSpectrumLowHz / binHz_), 1, maxBin - static_cast<int>(kSpectrumBands));
  const int topBin = clampi(roundToInt(topHz / binHz_), current + static_cast<int>(kSpectrumBands), maxBin);
  for (size_t b = 0; b < kSpectrumBands; ++b) {
    const int remaining = static_cast<int>(kSpectrumBands - b);
    const float ratio = static_cast<float>(topBin) / static_cast<float>(current);
    const float ideal = static_cast<float>(current) * std::pow(ratio, 1.0f / static_cast<float>(remaining));
    int next = roundToInt(ideal);
    if (next < current + 1) next = current + 1;
    if (next > topBin - (remaining - 1)) next = topBin - (remaining - 1);
    spectrumRanges_[b].first = static_cast<uint16_t>(current);
    spectrumRanges_[b].last = static_cast<uint16_t>(next);
    current = next;
    const float tilt = kTiltDbPerOctave * logBase2(rangeCenterHz(spectrumRanges_[b]) / 1000.0f);
    spectrumTiltDb_[b] = clampf(tilt, kTiltMinDb, kTiltMaxDb);
  }

  ranges3_[kLow] = rangeForFrequencies(30.0f, 250.0f);
  ranges3_[kMid] = rangeForFrequencies(250.0f, 2000.0f);
  ranges3_[kHigh] = rangeForFrequencies(2000.0f, topHz);

  ranges5_[0] = rangeForFrequencies(30.0f, 80.0f);      // sub-bass
  ranges5_[1] = rangeForFrequencies(80.0f, 250.0f);     // bass
  ranges5_[2] = rangeForFrequencies(250.0f, 1500.0f);   // mid
  ranges5_[3] = rangeForFrequencies(1500.0f, 5000.0f);  // presence
  ranges5_[4] = rangeForFrequencies(5000.0f, topHz);    // brilliance

  beatRange_ = rangeForFrequencies(kBeatLowHz, kBeatHighHz);

  noise_ = defaultNoiseProfile();
  calibrating_ = false;
  resultReady_ = false;
  reset();
  return true;
}

void AudioAnalyzer::reset() {
  memset(history_, 0, sizeof(history_));
  spectrumReference_ = kReferenceFloorDb;
  for (size_t b = 0; b < kBands3; ++b) reference3_[b] = kReferenceFloorDb;
  for (size_t b = 0; b < kBands5; ++b) reference5_[b] = kReferenceFloorDb;
  vuPrimed_ = false;
  vuAverage_ = 0.0f;
  vuChannelAverage_ = 0.0f;
  beatWarmup_ = kWarmupHops;
  previousBeatPower_ = 0.0f;
  beatBaseline_ = 0.0f;
  fluxMean_ = 0.0f;
  fluxVariance_ = 1.0f;
  sinceBeat_ = kBeatRefractory;
  centroid_ = 0.5f;
}

AudioAnalyzer::BinRange AudioAnalyzer::rangeForFrequencies(float lowHz, float highHz) const {
  const int maxBin = static_cast<int>(kFftSize / 2);
  const int first = clampi(roundToInt(lowHz / binHz_), 1, maxBin - 1);
  const int last = clampi(roundToInt(highHz / binHz_), first + 1, maxBin);
  BinRange range;
  range.first = static_cast<uint16_t>(first);
  range.last = static_cast<uint16_t>(last);
  return range;
}

float AudioAnalyzer::sumPower(const BinRange& range) const {
  float sum = 0.0f;
  for (uint16_t k = range.first; k < range.last; ++k) sum += power_[k];
  return sum;
}

float AudioAnalyzer::rangeCenterHz(const BinRange& range) const {
  // Geometric mean of the first and last bin centre frequencies.
  const float first = static_cast<float>(range.first);
  const float last = static_cast<float>(range.last - 1);
  return std::sqrt(first * (last > first ? last : first)) * binHz_;
}

float AudioAnalyzer::spectrumBandCenterHz(size_t band) const {
  return band < kSpectrumBands ? rangeCenterHz(spectrumRanges_[band]) : 0.0f;
}

float AudioAnalyzer::bands3CenterHz(size_t band) const {
  return band < kBands3 ? rangeCenterHz(ranges3_[band]) : 0.0f;
}

float AudioAnalyzer::noiseInRange(const BinRange& range, float variance) const {
  // A white-noise bin holds 4 * variance / N with the scaling used here.
  const float perBin = 4.0f * variance / static_cast<float>(kFftSize);
  float sum = 0.0f;
  for (uint16_t k = range.first; k < range.last; ++k) {
    const float hz = maxf(static_cast<float>(k) * binHz_, 1.0f);
    float boostDb = 0.0f;
    if (hz < kRoomNoiseCornerHz) boostDb = minf(6.0f * logBase2(kRoomNoiseCornerHz / hz), kRoomNoiseMaxBoostDb);
    sum += perBin * dbToPower(boostDb);
  }
  return powerToDb(sum);
}

NoiseProfile AudioAnalyzer::defaultNoiseProfile(float levelDb) const {
  // levelDb is referenced to a full-scale sine: power = 2 * variance.
  const float variance = 0.5f * dbToPower(levelDb);
  NoiseProfile profile;
  profile.levelDb = levelDb;
  for (size_t b = 0; b < kSpectrumBands; ++b) profile.spectrumDb[b] = noiseInRange(spectrumRanges_[b], variance);
  for (size_t b = 0; b < kBands3; ++b) profile.bands3Db[b] = noiseInRange(ranges3_[b], variance);
  for (size_t b = 0; b < kBands5; ++b) profile.bands5Db[b] = noiseInRange(ranges5_[b], variance);
  profile.beatDb = noiseInRange(beatRange_, variance);
  return profile;
}

void AudioAnalyzer::processHop(const float* samples, float rmsLeft, float rmsRight, MicStatus mic,
                               AudioFrame& out) {
  const float dt = hopSeconds_;

  // 1. Slide the analysis window by one hop.
  memmove(history_, history_ + kHopSize, (kFftSize - kHopSize) * sizeof(float));
  memcpy(history_ + (kFftSize - kHopSize), samples, kHopSize * sizeof(float));

  float sumSquares = 0.0f;
  for (size_t i = 0; i < kHopSize; ++i) sumSquares += samples[i] * samples[i];
  const float meanSquare = sumSquares / static_cast<float>(kHopSize);
  const float levelDb = powerToDb(2.0f * meanSquare);

  // 2. Power spectrum.
  for (size_t i = 0; i < kFftSize; ++i) {
    re_[i] = history_[i] * window_[i];
    im_[i] = 0.0f;
  }
  fft_.forward(re_, im_);
  for (size_t k = 0; k < kFftSize / 2; ++k) power_[k] = (re_[k] * re_[k] + im_[k] * im_[k]) * powerScale_;

  float spectrumPower[kSpectrumBands];
  float power3[kBands3];
  float power5[kBands5];
  for (size_t b = 0; b < kSpectrumBands; ++b) spectrumPower[b] = sumPower(spectrumRanges_[b]);
  for (size_t b = 0; b < kBands3; ++b) power3[b] = sumPower(ranges3_[b]);
  for (size_t b = 0; b < kBands5; ++b) power5[b] = sumPower(ranges5_[b]);
  const float beatPower = sumPower(beatRange_);

  if (calibrating_) accumulateCalibration(meanSquare, spectrumPower, power3, power5, beatPower);

  const bool silent = levelDb < noise_.levelDb + kGateDb;

  // 3. Analyser bands with one shared reference.
  float spectrumDb[kSpectrumBands];
  float peak = kReferenceFloorDb;
  for (size_t b = 0; b < kSpectrumBands; ++b) {
    spectrumDb[b] = powerToDb(spectrumPower[b]);
    if (spectrumDb[b] >= noise_.spectrumDb[b] + kGateDb) peak = maxf(peak, spectrumDb[b] + spectrumTiltDb_[b]);
  }
  spectrumReference_ = maxf(maxf(peak, spectrumReference_ - kSpectrumReleaseDbPerSec * dt), kReferenceFloorDb);
  float valueSum = 0.0f;
  float weightedSum = 0.0f;
  for (size_t b = 0; b < kSpectrumBands; ++b) {
    const float gate = noise_.spectrumDb[b] + spectrumTiltDb_[b] + kGateDb;
    const float top = maxf(spectrumReference_, gate + kMinSpanDb);
    const float bottom = maxf(top - kSpectrumRangeDb, gate);
    const float value = clamp01((spectrumDb[b] + spectrumTiltDb_[b] - bottom) / (top - bottom));
    out.spectrum[b] = value;
    valueSum += value;
    weightedSum += value * static_cast<float>(b);
  }

  // 4. Classic bands, each with its own reference.
  for (size_t b = 0; b < kBands3; ++b) {
    out.bands3[b] = normaliseBand(powerToDb(power3[b]), noise_.bands3Db[b], reference3_[b], dt, kBandRangeDb,
                                  kBandReleaseDbPerSec);
  }
  for (size_t b = 0; b < kBands5; ++b) {
    out.bands5[b] = normaliseBand(powerToDb(power5[b]), noise_.bands5Db[b], reference5_[b], dt, kBandRangeDb,
                                  kBandReleaseDbPerSec);
  }

  // 5. Loudness relative to the running average. The gate level is
  //    subtracted so the meter starts from zero exactly at the noise gate.
  const float noiseRms = dbToAmplitude(noise_.levelDb) * kInvSqrt2;
  const float gateRms = noiseRms * dbToAmplitude(kGateDb);
  if (silent) {
    out.vu = 0.0f;
    out.vuLeft = 0.0f;
    out.vuRight = 0.0f;
  } else {
    const float signal = maxf(std::sqrt(meanSquare) - gateRms, 0.0f);
    const float left = maxf(rmsLeft - gateRms, 0.0f);
    const float right = maxf(rmsRight - gateRms, 0.0f);
    const float channels = 0.5f * (left + right);
    if (!vuPrimed_) {
      vuAverage_ = signal;
      vuChannelAverage_ = channels;
      vuPrimed_ = true;
    } else {
      const float a = smoothingFactor(dt, kVuAverageTau);
      vuAverage_ += (signal - vuAverage_) * a;
      vuChannelAverage_ += (channels - vuChannelAverage_) * a;
    }
    // A floor on the divisor keeps a short blip right after silence from
    // being treated as "typical loudness".
    const float minimum = 2.0f * noiseRms;
    out.vu = minf(signal / maxf(vuAverage_, minimum), kVuMax);
    out.vuLeft = minf(left / maxf(vuChannelAverage_, minimum), kVuMax);
    out.vuRight = minf(right / maxf(vuChannelAverage_, minimum), kVuMax);
  }

  // 6. Beats: rise of the bass level above its recent (80 ms) level. The
  //    level is the power of two hops (less random fluctuation, the rise
  //    of a kick spans several hops anyway) with the noise floor folded in.
  const float bassPower = 0.5f * (beatPower + previousBeatPower_);
  previousBeatPower_ = beatPower;
  const float floorPower = dbToPower(noise_.beatDb);
  const float bassDb = powerToDb(bassPower + kBeatFloorFold * floorPower);
  const bool bassAudible = bassPower >= floorPower * dbToPower(kBeatAudibleDb);
  float rise = 0.0f;
  sinceBeat_ += dt;
  if (beatWarmup_ > 0) {
    --beatWarmup_;
    beatBaseline_ = bassDb;
  } else {
    rise = maxf(bassDb - beatBaseline_, 0.0f);
    beatBaseline_ += (bassDb - beatBaseline_) * smoothingFactor(dt, kBeatBaselineTau);
    const float deviation = maxf(std::sqrt(fluxVariance_), kBeatMinSd);
    const float threshold = maxf(kBeatMinRiseDb, fluxMean_ + kBeatZ * deviation);
    if (!silent && bassAudible && rise > threshold && sinceBeat_ >= kBeatRefractory) {
      ++beatCount_;
      sinceBeat_ = 0.0f;
    }
    // Robust running statistics of the rises (see kBeatClipSd).
    const float clipped = minf(rise, fluxMean_ + kBeatClipSd * deviation);
    const float a = smoothingFactor(dt, kBeatStatsTau);
    const float diff = clipped - fluxMean_;
    fluxMean_ += a * diff;
    fluxVariance_ = (1.0f - a) * (fluxVariance_ + a * diff * diff);
  }

  // 7. Spectral balance from the normalised analyser (0 = bass, 1 = treble).
  if (!silent && valueSum > 0.05f) {
    const float position = weightedSum / (valueSum * static_cast<float>(kSpectrumBands - 1));
    centroid_ += (position - centroid_) * smoothingFactor(dt, kCentroidTau);
  }

  out.sequence = ++sequence_;
  out.levelDb = levelDb;
  out.onset = (silent || !bassAudible) ? 0.0f : rise;
  out.centroid = centroid_;
  out.beatCount = beatCount_;
  out.silent = silent;
  out.mic = mic;

  if (calibrating_ && calibrationHops_ >= calibrationTarget_) finishCalibration();
}

void AudioAnalyzer::startCalibration(float seconds) {
  if (hopSeconds_ <= 0.0f) return;
  calibrating_ = true;
  resultReady_ = false;
  calibrationSkip_ = static_cast<uint32_t>(kCalibrationSettleSec / hopSeconds_);
  const float hops = maxf(seconds, 0.1f) / hopSeconds_;
  calibrationTarget_ = static_cast<uint32_t>(hops + 0.5f);
  if (calibrationTarget_ == 0) calibrationTarget_ = 1;
  calibrationHops_ = 0;
  calibrationLevel_ = 0.0f;
  calibrationBeat_ = 0.0f;
  memset(calibrationSpectrum_, 0, sizeof(calibrationSpectrum_));
  memset(calibration3_, 0, sizeof(calibration3_));
  memset(calibration5_, 0, sizeof(calibration5_));
}

void AudioAnalyzer::accumulateCalibration(float meanSquare, const float* spectrumPower, const float* power3,
                                          const float* power5, float beatPower) {
  // Skip the first hops: they still contain sound from before the request
  // (for example the click of the button).
  if (calibrationSkip_ > 0) {
    --calibrationSkip_;
    return;
  }
  // Average the power, not the dB values: the mean power is what the gate
  // has to stay above.
  calibrationLevel_ += meanSquare;
  for (size_t b = 0; b < kSpectrumBands; ++b) calibrationSpectrum_[b] += spectrumPower[b];
  for (size_t b = 0; b < kBands3; ++b) calibration3_[b] += power3[b];
  for (size_t b = 0; b < kBands5; ++b) calibration5_[b] += power5[b];
  calibrationBeat_ += beatPower;
  ++calibrationHops_;
}

void AudioAnalyzer::finishCalibration() {
  const float inv = 1.0f / static_cast<float>(calibrationHops_);
  CalibrationResult result;
  const float measuredDb = powerToDb(2.0f * calibrationLevel_ * inv);
  result.profile.levelDb = measuredDb + kCalibrationMarginDb;
  for (size_t b = 0; b < kSpectrumBands; ++b) {
    result.profile.spectrumDb[b] = powerToDb(calibrationSpectrum_[b] * inv) + kCalibrationMarginDb;
  }
  for (size_t b = 0; b < kBands3; ++b) {
    result.profile.bands3Db[b] = powerToDb(calibration3_[b] * inv) + kCalibrationMarginDb;
  }
  for (size_t b = 0; b < kBands5; ++b) {
    result.profile.bands5Db[b] = powerToDb(calibration5_[b] * inv) + kCalibrationMarginDb;
  }
  result.profile.beatDb = powerToDb(calibrationBeat_ * inv) + kCalibrationMarginDb;

  if (measuredDb > kCalibrationTooLoudDb) {
    result.status = CalibrationStatus::TooLoud;
  } else if (measuredDb < kCalibrationNoSignalDb) {
    result.status = CalibrationStatus::NoSignal;
  } else {
    result.status = CalibrationStatus::Ok;
    noise_ = result.profile;
  }
  result_ = result;
  resultReady_ = true;
  calibrating_ = false;
}

bool AudioAnalyzer::takeCalibrationResult(CalibrationResult& out) {
  if (!resultReady_) return false;
  out = result_;
  resultReady_ = false;
  return true;
}

}  // namespace spectrum
