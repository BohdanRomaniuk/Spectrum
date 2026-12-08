#include "Console.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace spectrum {

namespace {

const char* const kHelp[] = {
    "Commands:",
    "  status                      current settings",
    "  effect <1-10|name>          select an effect",
    "  variant <n|name|next>       select a variant of the current effect",
    "  set <param|index> <value>   change a parameter of the current effect",
    "  bright <1-10>               brightness level",
    "  glow <0-5>                  background glow level",
    "  power [on|off|toggle]       switch the light on or off",
    "  key <name> [hold-ms]        simulate a remote key (up down left right ok 0-9 star hash)",
    "  calibrate                   measure the room noise (keep the room quiet)",
    "  mic <auto|left|right|stereo>  microphone slot selection",
    "  audio                       live audio levels",
    "  ir layout <wavgat|keyes|learned>",
    "  ir learn | ir cancel        teach another NEC remote (17 keys in order)",
    "  ir clear                    forget the learned remote",
    "  ir monitor <on|off>         print every received infrared code",
    "  info                        firmware and system information",
    "  save | factory | reboot",
};

bool parseInt(const char* text, long& out) {
  if (text == nullptr || *text == '\0') return false;
  char* end = nullptr;
  const long value = strtol(text, &end, 10);
  if (end == text || *end != '\0') return false;
  out = value;
  return true;
}

char* nextToken(char*& cursor) {
  while (*cursor == ' ' || *cursor == '\t') ++cursor;
  if (*cursor == '\0') return nullptr;
  char* start = cursor;
  while (*cursor != '\0' && *cursor != ' ' && *cursor != '\t') ++cursor;
  if (*cursor != '\0') *cursor++ = '\0';
  return start;
}

bool equals(const char* a, const char* b) { return a != nullptr && strcmp(a, b) == 0; }

}  // namespace

Console::Console(Engine& engine, ConsoleHost& host)
    : engine_(engine), host_(host), length_(0), overflow_(false) {
  line_[0] = '\0';
}

void Console::reply(const char* format, ...) {
  char buffer[192];
  va_list args;
  va_start(args, format);
  vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);
  host_.write(buffer);
  host_.write("\r\n");
}

void Console::feed(char c, uint32_t nowMs) {
  if (c == '\r' || c == '\n') {
    if (overflow_) {
      reply("error: line too long");
    } else if (length_ > 0) {
      line_[length_] = '\0';
      execute(line_, nowMs);
    }
    length_ = 0;
    overflow_ = false;
    return;
  }
  if (c == '\b' || c == 0x7F) {
    if (length_ > 0) --length_;
    return;
  }
  if (length_ + 1 >= sizeof(line_)) {
    overflow_ = true;
    return;
  }
  line_[length_++] = static_cast<char>(tolower(static_cast<unsigned char>(c)));
}

void Console::printBanner() {
  reply("Spectrum-Modern sound-reactive light. Type 'help' for commands.");
}

void Console::printHelp() {
  for (size_t i = 0; i < sizeof(kHelp) / sizeof(kHelp[0]); ++i) reply("%s", kHelp[i]);
}

void Console::printStatus() {
  const SettingsData& settings = engine_.settings();
  Effect& effect = engine_.currentEffect();
  const EffectSettings& current = engine_.currentEffectSettings();
  reply("power %s | effect %u %s (%s) | brightness %u/%u | glow %u/%u | layer %s",
        engine_.poweredOn() ? "on" : "off", settings.effect + 1u, effect.name(), effect.variantName(current.variant),
        settings.brightness + 1u, static_cast<unsigned>(kBrightnessLevels), static_cast<unsigned>(settings.glow),
        static_cast<unsigned>(kGlowLevels - 1), engine_.layer() == Layer::Global ? "global" : "effect");
  const uint8_t horizontal = effect.axisParam(current.variant, Axis::Horizontal);
  const uint8_t vertical = effect.axisParam(current.variant, Axis::Vertical);
  for (uint8_t p = 0; p < effect.paramCount(); ++p) {
    const ParamSpec& spec = effect.param(p);
    reply("  %u %-8s = %d  [%d..%d]%s", static_cast<unsigned>(p), spec.name, current.params[p], spec.min, spec.max,
          p == horizontal ? "  left/right" : (p == vertical ? "  up/down" : ""));
  }
  reply("remote %s | mic %s", remoteLayoutName(host_.irLayout()),
        micModeName(static_cast<MicMode>(settings.micMode)));
}

void Console::execute(char* line, uint32_t nowMs) {
  char* cursor = line;
  char* command = nextToken(cursor);
  if (command == nullptr) return;
  char* first = nextToken(cursor);
  char* second = nextToken(cursor);

  if (equals(command, "help") || equals(command, "?")) {
    printHelp();
  } else if (equals(command, "status")) {
    printStatus();
  } else if (equals(command, "effect")) {
    commandEffect(first, nowMs);
  } else if (equals(command, "variant")) {
    commandVariant(first, nowMs);
  } else if (equals(command, "set")) {
    commandSet(first, second, nowMs);
  } else if (equals(command, "bright")) {
    long level = 0;
    if (!parseInt(first, level) || level < 1 || level > kBrightnessLevels) {
      reply("usage: bright <1-%u>", static_cast<unsigned>(kBrightnessLevels));
      return;
    }
    engine_.setBrightnessLevel(static_cast<int>(level - 1), nowMs);
    reply("brightness %ld", level);
  } else if (equals(command, "glow")) {
    long level = 0;
    if (!parseInt(first, level) || level < 0 || level >= kGlowLevels) {
      reply("usage: glow <0-%u>", static_cast<unsigned>(kGlowLevels - 1));
      return;
    }
    engine_.setGlowLevel(static_cast<int>(level), nowMs);
    reply("glow %ld", level);
  } else if (equals(command, "power")) {
    if (first == nullptr || equals(first, "toggle")) {
      engine_.setPower(!engine_.poweredOn(), nowMs);
    } else if (equals(first, "on") || equals(first, "off")) {
      engine_.setPower(equals(first, "on"), nowMs);
    } else {
      reply("usage: power [on|off|toggle]");
      return;
    }
    reply("power %s", engine_.poweredOn() ? "on" : "off");
  } else if (equals(command, "key")) {
    commandKey(first, second, nowMs);
  } else if (equals(command, "calibrate")) {
    engine_.requestCalibration(nowMs);
    reply("calibrating: keep the room quiet for a few seconds");
  } else if (equals(command, "mic")) {
    commandMic(first, nowMs);
  } else if (equals(command, "audio")) {
    char buffer[160];
    host_.describeAudio(buffer, sizeof(buffer));
    reply("%s", buffer);
  } else if (equals(command, "info")) {
    char buffer[160];
    host_.describeSystem(buffer, sizeof(buffer));
    reply("%s", buffer);
  } else if (equals(command, "ir")) {
    commandIr(first, second);
  } else if (equals(command, "save")) {
    host_.saveNow();
    reply("saved");
  } else if (equals(command, "factory")) {
    host_.factoryReset();
    reply("factory settings restored");
  } else if (equals(command, "reboot")) {
    reply("rebooting");
    host_.reboot();
  } else {
    reply("unknown command '%s' (type 'help')", command);
  }
}

void Console::commandEffect(char* argument, uint32_t nowMs) {
  long number = 0;
  int index = -1;
  if (parseInt(argument, number)) {
    if (number >= 1 && number <= kEffectCount) index = static_cast<int>(number - 1);
  } else {
    index = engine_.findEffect(argument);
  }
  if (index < 0) {
    reply("usage: effect <1-%u|name>", static_cast<unsigned>(kEffectCount));
    return;
  }
  engine_.selectEffect(static_cast<uint8_t>(index), nowMs);
  Effect& effect = engine_.currentEffect();
  reply("effect %d %s (%s)", index + 1, effect.name(), effect.variantName(engine_.currentEffectSettings().variant));
}

void Console::commandVariant(char* argument, uint32_t nowMs) {
  Effect& effect = engine_.currentEffect();
  if (argument == nullptr || equals(argument, "next")) {
    engine_.nextVariant(nowMs);
  } else {
    long number = 0;
    int index = -1;
    if (parseInt(argument, number)) {
      if (number >= 1 && number <= effect.variantCount()) index = static_cast<int>(number - 1);
    } else {
      for (uint8_t v = 0; v < effect.variantCount(); ++v) {
        if (equals(argument, effect.variantName(v))) index = v;
      }
    }
    if (index < 0) {
      reply("variants of %s:", effect.name());
      for (uint8_t v = 0; v < effect.variantCount(); ++v) reply("  %u %s", v + 1u, effect.variantName(v));
      return;
    }
    engine_.setVariant(static_cast<uint8_t>(index), nowMs);
  }
  reply("variant %s", effect.variantName(engine_.currentEffectSettings().variant));
}

void Console::commandSet(char* name, char* value, uint32_t nowMs) {
  Effect& effect = engine_.currentEffect();
  long number = 0;
  if (name == nullptr || !parseInt(value, number)) {
    reply("usage: set <param|index> <value>  (see 'status')");
    return;
  }
  int index = -1;
  long position = 0;
  if (parseInt(name, position)) {
    if (position >= 0 && position < effect.paramCount()) index = static_cast<int>(position);
  } else {
    for (uint8_t p = 0; p < effect.paramCount(); ++p) {
      if (equals(name, effect.param(p).name)) index = p;
    }
  }
  if (index < 0) {
    reply("%s has no parameter '%s'", effect.name(), name);
    return;
  }
  engine_.setParam(static_cast<uint8_t>(index), static_cast<int>(number), nowMs);
  reply("%s = %d", effect.param(static_cast<uint8_t>(index)).name,
        engine_.currentEffectSettings().params[index]);
}

void Console::commandKey(char* name, char* holdMs, uint32_t nowMs) {
  Key key = Key::None;
  if (!keyFromName(name, key)) {
    reply("usage: key <up|down|left|right|ok|0-9|star|hash> [hold-ms]");
    return;
  }
  long hold = 0;
  if (holdMs != nullptr && (!parseInt(holdMs, hold) || hold < 0 || hold > 10000)) {
    reply("hold time must be 0..10000 ms");
    return;
  }
  // Replays what the remote would send: a press, a hold event every
  // 108 ms, and the release.
  KeyEvent event;
  event.key = key;
  event.phase = KeyPhase::Press;
  event.holdMs = 0;
  engine_.handleKey(event, nowMs);
  for (long t = 108; t <= hold; t += 108) {
    event.phase = KeyPhase::Hold;
    event.holdMs = static_cast<uint32_t>(t);
    engine_.handleKey(event, nowMs);
  }
  event.phase = KeyPhase::Release;
  event.holdMs = static_cast<uint32_t>(hold);
  engine_.handleKey(event, nowMs);
  reply("key %s", keyName(key));
}

void Console::commandIr(char* action, char* argument) {
  if (equals(action, "learn")) {
    host_.irLearn(true);
    reply("learning: press the 17 keys in this order: up down left right ok 1 2 3 4 5 6 7 8 9 0 * #");
  } else if (equals(action, "cancel")) {
    host_.irLearn(false);
    reply("learning cancelled");
  } else if (equals(action, "clear")) {
    host_.irClear();
    reply("learned remote cleared, layout %s", remoteLayoutName(host_.irLayout()));
  } else if (equals(action, "monitor")) {
    if (equals(argument, "on") || equals(argument, "off")) host_.setIrMonitor(equals(argument, "on"));
    reply("ir monitor %s", host_.irMonitor() ? "on" : "off");
  } else if (equals(action, "layout")) {
    RemoteLayout layout;
    if (!remoteLayoutFromName(argument, layout)) {
      reply("usage: ir layout <wavgat|keyes|learned>");
    } else if (!host_.irSetLayout(layout)) {
      reply("no learned remote yet: use 'ir learn' first");
    } else {
      reply("remote layout %s", remoteLayoutName(layout));
    }
  } else {
    reply("usage: ir <learn|cancel|clear|monitor|layout>  (layout %s)", remoteLayoutName(host_.irLayout()));
  }
}

void Console::commandMic(char* argument, uint32_t nowMs) {
  for (uint8_t m = 0; m < kMicModeCount; ++m) {
    if (equals(argument, micModeName(static_cast<MicMode>(m)))) {
      engine_.setMicMode(static_cast<MicMode>(m), nowMs);
      reply("mic %s", micModeName(static_cast<MicMode>(m)));
      return;
    }
  }
  reply("usage: mic <auto|left|right|stereo>  (now %s)",
        micModeName(static_cast<MicMode>(engine_.settings().micMode)));
}

}  // namespace spectrum
