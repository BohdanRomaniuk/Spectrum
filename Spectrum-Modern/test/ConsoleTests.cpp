// Tests of the serial console with a fake platform.

#include <stdio.h>
#include <string.h>

#include <string>

#include "../src/ui/Console.h"
#include "TestHarness.h"

using namespace spectrum;

namespace {

class FakeHost : public ConsoleHost {
 public:
  FakeHost()
      : reboots(0), factoryResets(0), saves(0), monitor(false), learnCalls(0), learning(false), clears(0),
        layout(RemoteLayout::Wavgat), learnedAvailable(false) {}

  void write(const char* text) override { output += text; }
  void reboot() override { ++reboots; }
  void factoryReset() override { ++factoryResets; }
  void saveNow() override { ++saves; }
  void setIrMonitor(bool on) override { monitor = on; }
  bool irMonitor() const override { return monitor; }
  void irLearn(bool start) override {
    ++learnCalls;
    learning = start;
  }
  void irClear() override {
    ++clears;
    if (layout == RemoteLayout::Learned) layout = RemoteLayout::Wavgat;
  }
  bool irSetLayout(RemoteLayout value) override {
    if (value == RemoteLayout::Learned && !learnedAvailable) return false;
    layout = value;
    return true;
  }
  RemoteLayout irLayout() const override { return layout; }
  void describeAudio(char* buffer, size_t size) override { snprintf(buffer, size, "level -42 dBFS"); }
  void describeSystem(char* buffer, size_t size) override { snprintf(buffer, size, "firmware test"); }

  std::string output;
  int reboots;
  int factoryResets;
  int saves;
  bool monitor;
  int learnCalls;
  bool learning;
  int clears;
  RemoteLayout layout;
  bool learnedAvailable;
};

struct ConsoleRig {
  ConsoleRig() : engine(effects), console(engine, host), now(5000) {
    effects.begin(30);
    SettingsData settings;
    makeDefaultSettings(settings, effects);
    engine.begin(30, settings, 0);
  }
  // Types a line (as a terminal would, with CR LF) and returns the reply.
  std::string type(const char* line) {
    host.output.clear();
    for (const char* c = line; *c != '\0'; ++c) console.feed(*c, now);
    console.feed('\r', now);
    console.feed('\n', now);
    now += 100;
    return host.output;
  }
  bool says(const char* line, const char* expected) {
    const std::string reply = type(line);
    if (reply.find(expected) != std::string::npos) return true;
    printf("  '%s' replied: %s\n", line, reply.c_str());
    return false;
  }

  EffectList effects;
  Engine engine;
  FakeHost host;
  Console console;
  uint32_t now;
};

}  // namespace

TEST(console_help_and_unknown_commands) {
  ConsoleRig rig;
  CHECK(rig.says("help", "Commands:"));
  CHECK(rig.says("?", "ir learn"));
  CHECK(rig.says("dance", "unknown command 'dance'"));
  CHECK(rig.type("").empty());       // an empty line is ignored
  CHECK(rig.type("   \t ").empty());
}

TEST(console_effects_and_variants) {
  ConsoleRig rig;
  CHECK(rig.says("effect 3", "effect 3 stripes5"));
  CHECK_EQ(rig.engine.effectIndex(), 2);
  CHECK(rig.says("effect spectrum", "effect 9 spectrum (center)"));
  CHECK_EQ(rig.engine.effectIndex(), 8);
  CHECK(rig.says("effect 11", "usage"));
  CHECK(rig.says("effect", "usage"));
  CHECK(rig.says("effect 3x", "usage"));
  CHECK_EQ(rig.engine.effectIndex(), 8);

  CHECK(rig.says("variant linear", "variant linear"));
  CHECK_EQ(rig.engine.currentEffectSettings().variant, 1);
  CHECK(rig.says("variant 1", "variant center"));
  CHECK(rig.says("variant", "variant linear"));  // no argument: next variant
  CHECK(rig.says("variant next", "variant center"));
  CHECK(rig.says("variant 7", "variants of spectrum"));
  CHECK(rig.says("variant disco", "2 linear"));
}

TEST(console_parameters) {
  ConsoleRig rig;
  CHECK(rig.says("set sens 8", "vu has no parameter 'sens'"));
  CHECK(rig.says("set gain 8", "gain = 8"));
  CHECK_EQ(rig.engine.currentEffectSettings().params[1], 8);
  CHECK(rig.says("set 0 99", "smooth = 10"));  // clamped to the range
  CHECK(rig.says("set 5 1", "has no parameter"));
  CHECK(rig.says("set gain", "usage"));
  CHECK(rig.says("set gain loud", "usage"));
  CHECK(rig.says("status", "gain     = 8"));
  CHECK(rig.says("status", "up/down"));
}

TEST(console_brightness_glow_and_power) {
  ConsoleRig rig;
  CHECK(rig.says("bright 10", "brightness 10"));
  CHECK_EQ(rig.engine.settings().brightness, 9);
  CHECK(rig.says("bright 0", "usage"));
  CHECK(rig.says("bright 11", "usage"));
  CHECK(rig.says("glow 0", "glow 0"));
  CHECK_EQ(rig.engine.settings().glow, 0);
  CHECK(rig.says("glow 6", "usage"));
  CHECK(rig.says("power off", "power off"));
  CHECK(!rig.engine.poweredOn());
  CHECK(rig.says("power", "power on"));
  CHECK(rig.says("power toggle", "power off"));
  CHECK(rig.says("power maybe", "usage"));
  CHECK(!rig.engine.poweredOn());
}

TEST(console_replays_remote_keys) {
  ConsoleRig rig;
  CHECK(rig.says("key 5", "key 5"));
  CHECK_EQ(rig.engine.effectIndex(), 4);
  CHECK(rig.says("key 0", "key 0"));
  CHECK_EQ(rig.engine.effectIndex(), 9);
  CHECK(rig.says("key # ", "key hash"));
  CHECK_EQ(rig.engine.currentEffectSettings().variant, 1);
  CHECK(rig.says("key 0 1600", "key 0"));  // long press: calibration, no effect change
  CHECK_EQ(rig.engine.effectIndex(), 9);
  CHECK(rig.engine.takeCalibrationRequest());
  CHECK(rig.says("key sideways", "usage"));
  CHECK(rig.says("key up 20000", "hold time"));
}

TEST(console_platform_commands) {
  ConsoleRig rig;
  CHECK(rig.says("calibrate", "calibrating"));
  CHECK(rig.engine.takeCalibrationRequest());
  CHECK(rig.says("mic right", "mic right"));
  CHECK_EQ(rig.engine.settings().micMode, static_cast<uint8_t>(MicMode::Right));
  CHECK(rig.says("mic both", "usage"));
  CHECK(rig.says("audio", "level -42 dBFS"));
  CHECK(rig.says("info", "firmware test"));
  CHECK(rig.says("save", "saved"));
  CHECK_EQ(rig.host.saves, 1);
  CHECK(rig.says("factory", "factory settings"));
  CHECK_EQ(rig.host.factoryResets, 1);
  CHECK(rig.says("reboot", "rebooting"));
  CHECK_EQ(rig.host.reboots, 1);
}

TEST(console_infrared_commands) {
  ConsoleRig rig;
  CHECK(rig.says("ir monitor on", "ir monitor on"));
  CHECK(rig.host.monitor);
  CHECK(rig.says("ir monitor", "ir monitor on"));  // shows the state
  CHECK(rig.says("ir monitor off", "ir monitor off"));
  CHECK(rig.says("ir layout keyes", "remote layout keyes"));
  CHECK(rig.host.layout == RemoteLayout::Keyes);
  CHECK(rig.says("ir layout learned", "ir learn"));  // nothing learned yet
  CHECK(rig.host.layout == RemoteLayout::Keyes);
  CHECK(rig.says("ir layout sony", "usage"));
  CHECK(rig.says("ir learn", "up down left right ok"));
  CHECK(rig.host.learning);
  CHECK(rig.says("ir cancel", "cancelled"));
  CHECK(!rig.host.learning);
  CHECK(rig.says("ir clear", "cleared"));
  CHECK_EQ(rig.host.clears, 1);
  CHECK(rig.says("ir", "layout keyes"));
}

TEST(console_line_editing) {
  ConsoleRig rig;
  // Upper case is accepted, backspace edits the line.
  CHECK(rig.says("EFFECT 4", "effect 4"));
  CHECK(rig.says("effect 7\b6", "effect 6"));
  // A line longer than the buffer is rejected as a whole.
  std::string longLine = "effect 2 ";
  longLine.append(200, 'x');
  CHECK(rig.says(longLine.c_str(), "line too long"));
  CHECK_EQ(rig.engine.effectIndex(), 5);
  // The console keeps working afterwards; LF alone also ends a line.
  rig.host.output.clear();
  const char* line = "effect 1\n";
  for (const char* c = line; *c != '\0'; ++c) rig.console.feed(*c, rig.now);
  CHECK(rig.host.output.find("effect 1 vu") != std::string::npos);
  CHECK_EQ(rig.engine.effectIndex(), 0);
}

TEST(console_banner_and_status) {
  ConsoleRig rig;
  rig.host.output.clear();
  rig.console.printBanner();
  CHECK(rig.host.output.find("help") != std::string::npos);
  CHECK(rig.says("status", "power on | effect 1 vu (center)"));
  CHECK(rig.says("status", "remote wavgat | mic auto"));
}
