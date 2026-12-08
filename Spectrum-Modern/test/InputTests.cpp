// Tests of the control inputs: key names, NEC decoder, remote keymaps,
// key events and the push button.

#include <string.h>

#include <vector>

#include "../src/core/MathUtil.h"
#include "../src/input/Button.h"
#include "../src/input/Keys.h"
#include "../src/input/NecDecoder.h"
#include "../src/input/RemoteInput.h"
#include "../src/input/RemoteKeymap.h"
#include "TestHarness.h"

using namespace spectrum;

namespace {

// Command bytes of the two built-in remotes in learning order (up, down,
// left, right, ok, 1-9, 0, *, #), as measured on real remotes.
const uint8_t kWavgat[kKeyCount] = {0x18, 0x52, 0x08, 0x5A, 0x1C, 0x45, 0x46, 0x47, 0x44,
                                    0x40, 0x43, 0x07, 0x15, 0x09, 0x19, 0x16, 0x0D};
const uint8_t kKeyes[kKeyCount] = {0x46, 0x15, 0x44, 0x43, 0x40, 0x16, 0x19, 0x0D, 0x0C,
                                   0x18, 0x5E, 0x08, 0x1C, 0x5A, 0x52, 0x42, 0x4A};

// Falling-edge times of one NEC frame that starts at `start` (microseconds).
// `stretch` scales every interval, as a slow or fast remote would.
std::vector<uint32_t> frameEdges(uint32_t start, uint8_t b0, uint8_t b1, uint8_t b2, uint8_t b3,
                                 float stretch = 1.0f) {
  const uint32_t bits = static_cast<uint32_t>(b0) | (static_cast<uint32_t>(b1) << 8) |
                        (static_cast<uint32_t>(b2) << 16) | (static_cast<uint32_t>(b3) << 24);
  std::vector<uint32_t> edges;
  uint32_t t = start;
  edges.push_back(t);
  t += static_cast<uint32_t>(13500.0f * stretch);
  edges.push_back(t);
  for (int i = 0; i < 32; ++i) {
    t += static_cast<uint32_t>(((bits >> i) & 1u ? 2250.0f : 1125.0f) * stretch);
    edges.push_back(t);
  }
  return edges;
}

std::vector<uint32_t> necFrame(uint32_t start, uint16_t address, uint8_t command, float stretch = 1.0f) {
  return frameEdges(start, static_cast<uint8_t>(address), static_cast<uint8_t>(~address), command,
                    static_cast<uint8_t>(~command), stretch);
}

std::vector<uint32_t> repeatCode(uint32_t start) {
  std::vector<uint32_t> edges;
  edges.push_back(start);
  edges.push_back(start + 11250);
  return edges;
}

void feedAll(NecDecoder& decoder, const std::vector<uint32_t>& edges, std::vector<NecFrame>& frames) {
  for (size_t i = 0; i < edges.size(); ++i) {
    NecFrame frame;
    if (decoder.feed(edges[i], frame)) frames.push_back(frame);
  }
}

}  // namespace

// -------------------------------------------------------------------- keys

TEST(keys_order_names_and_digits) {
  for (uint8_t i = 0; i < kKeyCount; ++i) {
    const Key key = keyAt(i);
    CHECK(key != Key::None);
    CHECK_EQ(keyIndex(key), i);
    Key parsed = Key::None;
    CHECK(keyFromName(keyName(key), parsed));
    CHECK(parsed == key);
  }
  CHECK(keyAt(kKeyCount) == Key::None);
  CHECK_EQ(keyIndex(Key::None), -1);
  CHECK(strcmp(keyName(Key::None), "none") == 0);

  Key key = Key::None;
  CHECK(keyFromName("*", key) && key == Key::Star);
  CHECK(keyFromName("#", key) && key == Key::Hash);
  CHECK(keyFromName("0", key) && key == Key::Num0);
  CHECK(!keyFromName("ten", key));
  CHECK(!keyFromName(nullptr, key));

  CHECK_EQ(keyDigit(Key::Num1), 1);
  CHECK_EQ(keyDigit(Key::Num9), 9);
  CHECK_EQ(keyDigit(Key::Num0), 0);
  CHECK_EQ(keyDigit(Key::Ok), -1);
  CHECK_EQ(keyDigit(Key::Hash), -1);
}

// ------------------------------------------------------------- NEC decoder

TEST(nec_decodes_a_frame) {
  NecDecoder decoder;
  std::vector<NecFrame> frames;
  feedAll(decoder, necFrame(1000, 0x00, 0x1C), frames);
  CHECK_EQ(frames.size(), 1u);
  if (frames.size() != 1) return;
  CHECK_EQ(frames[0].address, 0x00);
  CHECK_EQ(frames[0].command, 0x1C);
  CHECK(!frames[0].repeat);
  CHECK_EQ(frames[0].raw, 0xE31CFF00u);
}

TEST(nec_reports_repeat_codes_while_a_key_is_held) {
  NecDecoder decoder;
  std::vector<NecFrame> frames;
  feedAll(decoder, necFrame(0, 0x00, 0x52), frames);
  for (uint32_t k = 1; k <= 3; ++k) feedAll(decoder, repeatCode(k * 108000u), frames);
  CHECK_EQ(frames.size(), 4u);
  for (size_t i = 1; i < frames.size(); ++i) {
    CHECK(frames[i].repeat);
    CHECK_EQ(frames[i].command, 0x52);
  }
}

TEST(nec_ignores_a_repeat_after_a_pause) {
  // A repeat code long after the last frame belongs to a press whose frame
  // was lost; it must not repeat the old key.
  NecDecoder decoder;
  std::vector<NecFrame> frames;
  feedAll(decoder, necFrame(0, 0x00, 0x52), frames);
  feedAll(decoder, repeatCode(400000), frames);
  feedAll(decoder, repeatCode(508000), frames);
  CHECK_EQ(frames.size(), 1u);
}

TEST(nec_tolerates_slow_and_fast_remotes) {
  const float stretches[] = {0.94f, 0.97f, 1.03f, 1.08f};
  for (size_t s = 0; s < sizeof(stretches) / sizeof(stretches[0]); ++s) {
    NecDecoder decoder;
    std::vector<NecFrame> frames;
    feedAll(decoder, necFrame(5000, 0x00, 0x5A, stretches[s]), frames);
    CHECK_EQ(frames.size(), 1u);
    if (!frames.empty()) CHECK_EQ(frames[0].command, 0x5A);
  }
}

TEST(nec_recovers_after_a_broken_frame) {
  NecDecoder decoder;
  std::vector<NecFrame> frames;
  // The first frame is cut off after 10 bits (the remote was moved away) ...
  std::vector<uint32_t> broken = necFrame(0, 0x00, 0x45);
  broken.resize(12);
  feedAll(decoder, broken, frames);
  // ... and the next press arrives 30 ms later.
  feedAll(decoder, necFrame(broken.back() + 30000, 0x00, 0x46), frames);
  CHECK_EQ(frames.size(), 1u);
  if (!frames.empty()) CHECK_EQ(frames[0].command, 0x46);

  // The interval that breaks a frame may itself be the start of a leader.
  NecDecoder second;
  frames.clear();
  feedAll(second, broken, frames);
  feedAll(second, necFrame(broken.back() + 13500, 0x00, 0x47), frames);
  CHECK_EQ(frames.size(), 1u);
  if (!frames.empty()) CHECK_EQ(frames[0].command, 0x47);
}

TEST(nec_rejects_a_corrupt_command) {
  NecDecoder decoder;
  std::vector<NecFrame> frames;
  feedAll(decoder, frameEdges(0, 0x00, 0xFF, 0x1C, 0xE2), frames);  // ~0x1C would be 0xE3
  CHECK(frames.empty());
  // A repeat code must not resurrect a rejected frame.
  feedAll(decoder, repeatCode(108000), frames);
  CHECK(frames.empty());
}

TEST(nec_accepts_extended_addresses) {
  NecDecoder decoder;
  std::vector<NecFrame> frames;
  feedAll(decoder, frameEdges(0, 0x34, 0x12, 0x07, 0xF8), frames);
  CHECK_EQ(frames.size(), 1u);
  if (!frames.empty()) {
    CHECK_EQ(frames[0].address, 0x1234);
    CHECK_EQ(frames[0].command, 0x07);
  }
}

TEST(nec_survives_the_microsecond_counter_wrapping) {
  NecDecoder decoder;
  std::vector<NecFrame> frames;
  const uint32_t start = 0xFFFFFFFFu - 30000u;  // wraps in the middle of the frame
  feedAll(decoder, necFrame(start, 0x00, 0x19), frames);
  feedAll(decoder, repeatCode(start + 108000u), frames);
  CHECK_EQ(frames.size(), 2u);
  if (frames.size() == 2) {
    CHECK_EQ(frames[0].command, 0x19);
    CHECK(frames[1].repeat);
  }
}

TEST(nec_ignores_random_edges) {
  // Light from lamps and sunlight produces random edges; they must never
  // turn into key presses.
  NecDecoder decoder;
  Random random(31337);
  uint32_t t = 0;
  int frames = 0;
  for (int i = 0; i < 200000; ++i) {
    t += 100 + random.below(20000);
    NecFrame frame;
    if (decoder.feed(t, frame)) ++frames;
  }
  CHECK_EQ(frames, 0);
}

// ---------------------------------------------------------------- keymap

TEST(keymap_built_in_layouts) {
  RemoteKeymap keymap;
  CHECK(keymap.layout() == RemoteLayout::Wavgat);
  for (uint8_t i = 0; i < kKeyCount; ++i) CHECK(keymap.lookup(0x00, kWavgat[i]) == keyAt(i));
  keymap.setLayout(RemoteLayout::Keyes);
  for (uint8_t i = 0; i < kKeyCount; ++i) CHECK(keymap.lookup(0x00, kKeyes[i]) == keyAt(i));
  // Unknown commands and other addresses (a TV remote, for example) are ignored.
  CHECK(keymap.lookup(0x00, 0xFF) == Key::None);
  CHECK(keymap.lookup(0x01, kKeyes[0]) == Key::None);
  CHECK(keymap.lookup(0x1234, kKeyes[0]) == Key::None);
}

TEST(keymap_tables_have_no_duplicates) {
  for (uint8_t i = 0; i < kKeyCount; ++i) {
    for (uint8_t j = static_cast<uint8_t>(i + 1); j < kKeyCount; ++j) {
      CHECK(kWavgat[i] != kWavgat[j]);
      CHECK(kKeyes[i] != kKeyes[j]);
    }
  }
}

TEST(keymap_learns_another_remote) {
  RemoteKeymap keymap;
  keymap.setLayout(RemoteLayout::Keyes);
  keymap.startLearning();
  CHECK(keymap.learning());
  CHECK(keymap.expectedKey() == Key::Up);
  CHECK(keymap.learn(0x1234, 0x10, true) == LearnResult::Ignored);  // repeat codes do not count
  for (uint8_t i = 0; i < kKeyCount; ++i) {
    const LearnResult result = keymap.learn(0x1234, static_cast<uint8_t>(0x10 + i), false);
    if (i + 1 < kKeyCount) {
      CHECK(result == LearnResult::Accepted);
      CHECK(keymap.expectedKey() == keyAt(static_cast<uint8_t>(i + 1)));
      // Pressing a key that was already taught is refused.
      CHECK(keymap.learn(0x1234, 0x10, false) == LearnResult::Duplicate);
      CHECK_EQ(keymap.learnIndex(), i + 1);
    } else {
      CHECK(result == LearnResult::Finished);
    }
  }
  CHECK(!keymap.learning());
  CHECK(keymap.layout() == RemoteLayout::Learned);
  CHECK(keymap.learnedComplete());
  for (uint8_t i = 0; i < kKeyCount; ++i) {
    CHECK(keymap.lookup(0x1234, static_cast<uint8_t>(0x10 + i)) == keyAt(i));
  }
  CHECK(keymap.lookup(0x0000, 0x10) == Key::None);
  CHECK(keymap.learn(0x1234, 0x40, false) == LearnResult::Ignored);  // not learning any more

  // The learned codes survive switching to a built-in layout and back.
  keymap.setLayout(RemoteLayout::Wavgat);
  CHECK(keymap.lookup(0x00, kWavgat[4]) == Key::Ok);
  keymap.setLayout(RemoteLayout::Learned);
  CHECK(keymap.lookup(0x1234, 0x14) == Key::Ok);

  keymap.clearLearned();
  CHECK(!keymap.learnedComplete());
  CHECK(keymap.layout() == RemoteLayout::Wavgat);
}

TEST(keymap_cancelled_learning_changes_nothing) {
  RemoteKeymap keymap;
  keymap.setLayout(RemoteLayout::Keyes);
  keymap.startLearning();
  CHECK(keymap.learn(0x77, 0x01, false) == LearnResult::Accepted);
  keymap.cancelLearning();
  CHECK(!keymap.learning());
  CHECK(keymap.expectedKey() == Key::None);
  CHECK(keymap.layout() == RemoteLayout::Keyes);
  CHECK(!keymap.learnedComplete());
  keymap.setLayout(RemoteLayout::Learned);  // nothing learned yet: refused
  CHECK(keymap.layout() == RemoteLayout::Keyes);
}

TEST(keymap_sanitizes_stored_data) {
  RemoteKeymap keymap;
  RemoteKeymapData data;
  memset(&data, 0, sizeof(data));
  data.layout = 9;
  keymap.setData(data);
  CHECK(keymap.layout() == RemoteLayout::Wavgat);

  data.layout = static_cast<uint8_t>(RemoteLayout::Learned);
  data.learned = 5;  // incomplete: cannot be the active layout
  keymap.setData(data);
  CHECK(keymap.layout() == RemoteLayout::Wavgat);

  data.learned = 200;
  keymap.setData(data);
  CHECK(!keymap.learnedComplete());

  for (uint8_t i = 0; i < kKeyCount; ++i) data.codes[i] = ((0x55u << 8) | (0x20u + i)) + 1u;
  data.learned = kKeyCount;
  keymap.setData(data);
  CHECK(keymap.layout() == RemoteLayout::Learned);
  CHECK(keymap.lookup(0x55, 0x22) == Key::Left);
}

TEST(keymap_layout_names) {
  for (uint8_t i = 0; i < kRemoteLayoutCount; ++i) {
    RemoteLayout layout;
    CHECK(remoteLayoutFromName(remoteLayoutName(static_cast<RemoteLayout>(i)), layout));
    CHECK(static_cast<uint8_t>(layout) == i);
  }
  RemoteLayout layout;
  CHECK(!remoteLayoutFromName("tv", layout));
  CHECK(!remoteLayoutFromName(nullptr, layout));
}

// ------------------------------------------------------------ key events

namespace {

std::vector<KeyEvent> drain(RemoteInput& input) {
  std::vector<KeyEvent> events;
  KeyEvent event;
  while (input.takeEvent(event)) events.push_back(event);
  return events;
}

}  // namespace

TEST(remote_press_hold_release) {
  RemoteInput input;
  input.onFrame(Key::Ok, false, 1000);
  input.onFrame(Key::Ok, true, 1108);
  input.onFrame(Key::Ok, true, 1216);
  input.update(1300);
  std::vector<KeyEvent> events = drain(input);
  CHECK_EQ(events.size(), 3u);
  if (events.size() == 3) {
    CHECK(events[0].key == Key::Ok && events[0].phase == KeyPhase::Press && events[0].holdMs == 0);
    CHECK(events[1].phase == KeyPhase::Hold && events[1].holdMs == 108);
    CHECK(events[2].phase == KeyPhase::Hold && events[2].holdMs == 216);
  }
  CHECK(input.heldKey() == Key::Ok);
  input.update(1216 + kRemoteReleaseTimeoutMs);  // not yet
  CHECK(drain(input).empty());
  input.update(1216 + kRemoteReleaseTimeoutMs + 1);
  events = drain(input);
  CHECK_EQ(events.size(), 1u);
  if (!events.empty()) {
    CHECK(events[0].key == Key::Ok && events[0].phase == KeyPhase::Release && events[0].holdMs == 216);
  }
  CHECK(input.heldKey() == Key::None);
}

TEST(remote_survives_one_lost_repeat_code) {
  RemoteInput input;
  input.onFrame(Key::Up, false, 0);
  for (uint32_t t = 0; t <= 330; ++t) {
    if (t == 108 || t == 324) input.onFrame(Key::Up, true, t);  // the repeat at 216 ms is lost
    input.update(t);
  }
  const std::vector<KeyEvent> events = drain(input);
  CHECK_EQ(events.size(), 3u);
  for (size_t i = 0; i < events.size(); ++i) CHECK(events[i].phase != KeyPhase::Release);
}

TEST(remote_new_frame_ends_the_previous_press) {
  RemoteInput input;
  input.onFrame(Key::Up, false, 0);
  input.onFrame(Key::Down, false, 60);
  input.onFrame(Key::Down, false, 200);  // the same key pressed again
  const std::vector<KeyEvent> events = drain(input);
  CHECK_EQ(events.size(), 5u);
  if (events.size() == 5) {
    CHECK(events[0].key == Key::Up && events[0].phase == KeyPhase::Press);
    CHECK(events[1].key == Key::Up && events[1].phase == KeyPhase::Release);
    CHECK(events[2].key == Key::Down && events[2].phase == KeyPhase::Press);
    CHECK(events[3].key == Key::Down && events[3].phase == KeyPhase::Release);
    CHECK(events[4].key == Key::Down && events[4].phase == KeyPhase::Press);
  }
}

TEST(remote_ignores_orphan_repeats_and_unknown_keys) {
  RemoteInput input;
  input.onFrame(Key::Left, true, 0);  // repeat without a press
  CHECK(drain(input).empty());
  input.onFrame(Key::Left, false, 100);
  input.onFrame(Key::None, false, 150);  // a code of another remote ends the press
  input.onFrame(Key::None, true, 258);
  const std::vector<KeyEvent> events = drain(input);
  CHECK_EQ(events.size(), 2u);
  if (events.size() == 2) {
    CHECK(events[0].phase == KeyPhase::Press);
    CHECK(events[1].phase == KeyPhase::Release);
  }
  CHECK(input.heldKey() == Key::None);
}

TEST(remote_queue_keeps_the_newest_events) {
  RemoteInput input;
  input.onFrame(Key::Num1, false, 0);
  for (uint32_t k = 1; k <= 11; ++k) input.onFrame(Key::Num1, true, k * 108);
  const std::vector<KeyEvent> events = drain(input);
  CHECK_EQ(events.size(), 8u);
  if (!events.empty()) CHECK_EQ(events.back().holdMs, 11u * 108u);
}

// ----------------------------------------------------------------- button

namespace {

struct ButtonLog {
  std::vector<ButtonEvent> events;
  std::vector<uint32_t> times;
};

// Runs the button for `untilMs`, 1 ms per step; `pressedAt(t)` gives the raw level.
template <typename Level>
ButtonLog runButton(uint32_t untilMs, Level pressedAt) {
  Button button;
  ButtonLog log;
  for (uint32_t t = 0; t <= untilMs; ++t) {
    const ButtonEvent event = button.update(pressedAt(t), t);
    if (event != ButtonEvent::None) {
      log.events.push_back(event);
      log.times.push_back(t);
    }
  }
  return log;
}

}  // namespace

TEST(button_single_click) {
  const ButtonLog log = runButton(2000, [](uint32_t t) { return t >= 100 && t < 250; });
  CHECK_EQ(log.events.size(), 1u);
  if (!log.events.empty()) {
    CHECK(log.events[0] == ButtonEvent::Click);
    // Reported once the double-click window after the release has passed.
    CHECK(log.times[0] > 250 + kButtonDoubleClickMs);
    CHECK(log.times[0] < 250 + kButtonDebounceMs + kButtonDoubleClickMs + 5);
  }
}

TEST(button_double_click) {
  const ButtonLog log = runButton(2000, [](uint32_t t) { return (t >= 100 && t < 200) || (t >= 330 && t < 420); });
  CHECK_EQ(log.events.size(), 1u);
  if (!log.events.empty()) CHECK(log.events[0] == ButtonEvent::DoubleClick);
}

TEST(button_long_press) {
  const ButtonLog log = runButton(3000, [](uint32_t t) { return t >= 100 && t < 1800; });
  CHECK_EQ(log.events.size(), 1u);
  if (!log.events.empty()) {
    CHECK(log.events[0] == ButtonEvent::LongPress);
    CHECK_EQ(log.times[0], 100 + kButtonDebounceMs + kButtonLongPressMs);
  }
}

TEST(button_debounces_contact_bounce) {
  // Contacts bounce for a few milliseconds on press and release.
  const ButtonLog log = runButton(2000, [](uint32_t t) {
    if (t >= 100 && t < 112) return (t / 3) % 2 == 0;
    if (t >= 300 && t < 309) return (t / 2) % 2 == 1;
    return t >= 112 && t < 300;
  });
  CHECK_EQ(log.events.size(), 1u);
  if (!log.events.empty()) CHECK(log.events[0] == ButtonEvent::Click);
  // A glitch shorter than the debounce time is ignored completely.
  const ButtonLog glitch = runButton(2000, [](uint32_t t) { return t >= 100 && t < 115; });
  CHECK(glitch.events.empty());
}
