// Tests of the platform-independent building blocks: maths helpers, colour,
// canvas and the checksummed record storage.

#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "../src/core/Canvas.h"
#include "../src/core/Color.h"
#include "../src/core/MathUtil.h"
#include "../src/core/Persist.h"
#include "FakeStore.h"
#include "TestHarness.h"

using namespace spectrum;

// ------------------------------------------------------------------ maths

TEST(math_smoothing_and_decay) {
  CHECK_EQ(smoothingFactor(0.01f, 0.0f), 1.0f);  // tau 0 jumps immediately
  CHECK_EQ(decayFactor(0.01f, 0.0f), 0.0f);
  // After one time constant 63.2 % of the distance is covered.
  CHECK_NEAR(smoothingFactor(1.0f, 1.0f), 0.632f, 0.001f);
  CHECK_NEAR(decayFactor(1.0f, 1.0f), 0.368f, 0.001f);
  // Frame-rate independence: two steps of dt equal one step of 2 dt.
  const float twoSteps = 1.0f - (1.0f - smoothingFactor(0.01f, 0.2f)) * (1.0f - smoothingFactor(0.01f, 0.2f));
  CHECK_NEAR(twoSteps, smoothingFactor(0.02f, 0.2f), 1e-6f);
}

TEST(math_parameter_mappings) {
  CHECK_NEAR(mapLinear(1, 1, 10, 0.0f, 9.0f), 0.0f, 1e-6f);
  CHECK_NEAR(mapLinear(10, 1, 10, 0.0f, 9.0f), 9.0f, 1e-6f);
  CHECK_NEAR(mapLinear(42, 1, 10, 0.0f, 9.0f), 9.0f, 1e-6f);  // clamped
  CHECK_NEAR(mapLinear(5, 5, 5, 2.0f, 3.0f), 2.0f, 1e-6f);    // empty input range
  CHECK_NEAR(mapGeometric(1, 1, 3, 1.0f, 100.0f), 1.0f, 1e-4f);
  CHECK_NEAR(mapGeometric(2, 1, 3, 1.0f, 100.0f), 10.0f, 1e-3f);  // geometric mean
  CHECK_NEAR(mapGeometric(3, 1, 3, 1.0f, 100.0f), 100.0f, 1e-2f);
  // Falling ranges work as well (used for "higher setting = faster").
  CHECK_NEAR(mapGeometric(10, 1, 10, 1.0f, 0.1f), 0.1f, 1e-5f);
}

TEST(math_decibels) {
  CHECK_NEAR(powerToDb(1.0f), 0.0f, 1e-5f);
  CHECK_NEAR(powerToDb(0.5f), -3.0103f, 1e-3f);
  CHECK_NEAR(powerToDb(0.0f), -140.0f, 1e-3f);   // floor instead of -inf
  CHECK_NEAR(powerToDb(-1.0f), -140.0f, 1e-3f);
  CHECK_NEAR(dbToAmplitude(-20.0f), 0.1f, 1e-6f);
  CHECK_NEAR(dbToAmplitude(6.0206f), 2.0f, 1e-4f);
}

TEST(math_random_is_deterministic_and_in_range) {
  Random a(7);
  Random b(7);
  for (int i = 0; i < 100; ++i) CHECK_EQ(a.next(), b.next());
  Random zero(0);  // a zero seed would lock xorshift at zero
  CHECK(zero.next() != 0u);
  Random r(99);
  float minimum = 1.0f;
  float maximum = 0.0f;
  for (int i = 0; i < 10000; ++i) {
    const float u = r.uniform();
    CHECK(u >= 0.0f && u < 1.0f);
    minimum = minf(minimum, u);
    maximum = maxf(maximum, u);
    CHECK(r.below(7) < 7u);
  }
  CHECK(minimum < 0.01f);
  CHECK(maximum > 0.99f);
  CHECK_EQ(r.below(0), 0u);
}

// ------------------------------------------------------------------ colour

TEST(color_hsv_anchors) {
  CHECK(hsv(hue::kRed, 255, 255) == makeRgb(255, 0, 0));
  CHECK(hsv(hue::kGreen, 255, 255) == makeRgb(0, 255, 0));
  CHECK(hsv(hue::kBlue, 255, 255) == makeRgb(0, 0, 255));
  CHECK(hsv(77, 0, 255) == kWhite);  // no saturation: white for every hue
  CHECK(hsv(77, 255, 0) == kBlack);  // no value: black
}

TEST(color_hsv_wheel_is_continuous_and_balanced) {
  // Neighbouring hues never jump, and every saturated hue has a similar
  // total output (the point of the balanced wheel).
  Rgb previous = hsv(255, 255, 255);
  for (int h = 0; h < 256; ++h) {
    const Rgb c = hsv(static_cast<uint8_t>(h), 255, 255);
    const int jump = abs(c.r - previous.r) + abs(c.g - previous.g) + abs(c.b - previous.b);
    CHECK(jump <= 24);
    const int sum = c.r + c.g + c.b;
    CHECK(sum >= 240 && sum <= 340);
    previous = c;
  }
}

TEST(color_operations) {
  const Rgb c = makeRgb(200, 100, 50);
  CHECK(scaled(c, 255) == c);
  CHECK(scaled(c, 0) == kBlack);
  CHECK(scaled(c, 128) == makeRgb(100, 50, 25));
  CHECK(scaledF(c, 2.0f) == c);  // clamped
  CHECK(scaledF(c, -1.0f) == kBlack);
  CHECK(mix(kBlack, kWhite, 0.0f) == kBlack);
  CHECK(mix(kBlack, kWhite, 1.0f) == kWhite);
  CHECK(mix(kBlack, kWhite, 0.5f) == makeRgb(128, 128, 128));
  CHECK(addSaturating(makeRgb(200, 10, 0), makeRgb(100, 10, 0)) == makeRgb(255, 20, 0));
  CHECK(brightest(makeRgb(1, 9, 5), makeRgb(8, 2, 5)) == makeRgb(8, 9, 5));
  CHECK_EQ(unitToByte(-0.5f), 0);
  CHECK_EQ(unitToByte(0.5f), 128);
  CHECK_EQ(unitToByte(3.0f), 255);
  CHECK_NEAR(perceptual(0.5f), 0.25f, 1e-6f);
}

TEST(color_gradient_sampling) {
  const GradientStop stops[] = {{0, makeRgb(0, 0, 0)}, {128, makeRgb(255, 0, 0)}, {255, makeRgb(255, 255, 255)}};
  CHECK(sampleGradient(stops, 3, 0.0f) == makeRgb(0, 0, 0));
  CHECK(sampleGradient(stops, 3, 1.0f) == makeRgb(255, 255, 255));
  CHECK(sampleGradient(stops, 3, 128.0f / 255.0f) == makeRgb(255, 0, 0));
  CHECK(sampleGradient(stops, 3, -4.0f) == makeRgb(0, 0, 0));
  CHECK(sampleGradient(nullptr, 0, 0.5f) == kBlack);
}

// ------------------------------------------------------------------ canvas

TEST(canvas_is_bounds_checked) {
  Rgb pixels[6];
  Canvas canvas(pixels, 4);  // only 4 of the 6 belong to the canvas
  pixels[4] = makeRgb(1, 2, 3);
  pixels[5] = makeRgb(1, 2, 3);
  canvas.clear();
  canvas.set(-1, kWhite);
  canvas.set(4, kWhite);
  canvas.add(100, kWhite);
  canvas.lighten(-7, kWhite);
  canvas.fillRange(-10, 100, makeRgb(9, 9, 9));
  CHECK(pixels[4] == makeRgb(1, 2, 3));
  CHECK(pixels[5] == makeRgb(1, 2, 3));
  CHECK(canvas.get(0) == makeRgb(9, 9, 9));
  CHECK(canvas.get(4) == kBlack);  // out of range reads as black
  canvas.fillRange(3, 1, kWhite);  // empty range: nothing happens
  CHECK(canvas.get(2) == makeRgb(9, 9, 9));
}

TEST(canvas_blend_and_scale) {
  Rgb from[3] = {kBlack, kBlack, kWhite};
  Rgb to[3] = {kWhite, makeRgb(100, 0, 0), kWhite};
  Rgb pixels[3];
  Canvas canvas(pixels, 3);
  canvas.blend(from, to, 0.5f);
  CHECK(canvas.get(0) == makeRgb(128, 128, 128));
  CHECK(canvas.get(1) == makeRgb(50, 0, 0));
  CHECK(canvas.get(2) == kWhite);
  // Blending in place (destination = target) is used by the crossfade.
  canvas.copyFrom(to);
  canvas.blend(from, canvas.pixels(), 0.0f);
  CHECK(canvas.get(0) == kBlack);
  canvas.fill(makeRgb(200, 100, 0));
  canvas.scaleAll(0.5f);
  CHECK(canvas.get(1) == makeRgb(100, 50, 0));
}

// ----------------------------------------------------------------- persist

TEST(persist_crc32_reference_values) {
  // Standard check value of CRC-32/ISO-HDLC.
  CHECK_EQ(crc32("123456789", 9), 0xCBF43926u);
  CHECK_EQ(crc32("", 0), 0u);
  // Chaining with the seed gives the CRC of the concatenation.
  const uint32_t first = crc32("12345", 5);
  CHECK_EQ(crc32("6789", 4, first), 0xCBF43926u);
}

namespace {

struct Sample {
  uint32_t a;
  float b;
  uint8_t c[5];
};

}  // namespace

TEST(persist_record_round_trip) {
  test::FakeStore store;
  Sample in;
  memset(&in, 0, sizeof(in));
  in.a = 0xDEADBEEFu;
  in.b = 1.5f;
  for (int i = 0; i < 5; ++i) in.c[i] = static_cast<uint8_t>(i * 3);
  CHECK(saveRecord(store, "sample", 0x11223344u, 3, &in, sizeof(in)));
  CHECK_EQ(store.size("sample"), sizeof(in) + kRecordOverhead);

  Sample out;
  memset(&out, 0xFF, sizeof(out));
  CHECK(loadRecord(store, "sample", 0x11223344u, 3, &out, sizeof(out)));
  CHECK(memcmp(&in, &out, sizeof(in)) == 0);
}

TEST(persist_rejects_damaged_or_foreign_records) {
  test::FakeStore store;
  Sample in;
  memset(&in, 0, sizeof(in));
  in.a = 42;
  CHECK(saveRecord(store, "sample", 0x11223344u, 3, &in, sizeof(in)));
  Sample out;
  CHECK(!loadRecord(store, "missing", 0x11223344u, 3, &out, sizeof(out)));
  CHECK(!loadRecord(store, "sample", 0x11223345u, 3, &out, sizeof(out)));  // other magic
  CHECK(!loadRecord(store, "sample", 0x11223344u, 4, &out, sizeof(out)));  // other version
  CHECK(!loadRecord(store, "sample", 0x11223344u, 3, &out, sizeof(out) - 1));  // other layout

  // Every single flipped bit is detected.
  const std::vector<uint8_t> original = store.raw("sample");
  for (size_t byte = 0; byte < original.size(); ++byte) {
    for (int bit = 0; bit < 8; ++bit) {
      std::vector<uint8_t> damaged = original;
      damaged[byte] = static_cast<uint8_t>(damaged[byte] ^ (1u << bit));
      store.setRaw("sample", damaged);
      if (loadRecord(store, "sample", 0x11223344u, 3, &out, sizeof(out))) {
        test::fail(__FILE__, __LINE__, "damaged record accepted");
        return;
      }
    }
  }
  // A truncated record is rejected as well.
  std::vector<uint8_t> truncated(original.begin(), original.end() - 1);
  store.setRaw("sample", truncated);
  CHECK(!loadRecord(store, "sample", 0x11223344u, 3, &out, sizeof(out)));
}

TEST(persist_limits_payload_size) {
  test::FakeStore store;
  std::vector<uint8_t> big(kMaxRecordPayload + 1, 0x5A);
  CHECK(!saveRecord(store, "big", 1, 1, big.data(), big.size()));
  CHECK(saveRecord(store, "max", 1, 1, big.data(), kMaxRecordPayload));
  CHECK(loadRecord(store, "max", 1, 1, big.data(), kMaxRecordPayload));
}
