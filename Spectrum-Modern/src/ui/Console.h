// Line-based serial console for setup, diagnostics and testing without the
// remote. Type `help` at 115200 baud for the list of commands.
//
// The console is platform independent: everything that touches hardware or
// storage goes through ConsoleHost, which the firmware implements on top of
// the ESP32 drivers and the unit tests implement with a fake.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../engine/Engine.h"
#include "../input/RemoteKeymap.h"

namespace spectrum {

class ConsoleHost {
 public:
  virtual ~ConsoleHost() {}
  virtual void write(const char* text) = 0;
  virtual void reboot() = 0;
  virtual void factoryReset() = 0;
  virtual void saveNow() = 0;
  virtual void setIrMonitor(bool on) = 0;
  virtual bool irMonitor() const = 0;
  virtual void irLearn(bool start) = 0;
  virtual void irClear() = 0;
  virtual bool irSetLayout(RemoteLayout layout) = 0;
  virtual RemoteLayout irLayout() const = 0;
  // One line each, without the trailing newline.
  virtual void describeAudio(char* buffer, size_t size) = 0;
  virtual void describeSystem(char* buffer, size_t size) = 0;
};

class Console {
 public:
  Console(Engine& engine, ConsoleHost& host);

  // Feeds one received character; a command runs at the end of each line.
  void feed(char c, uint32_t nowMs);
  // Runs one command line (the buffer is modified while parsing).
  void execute(char* line, uint32_t nowMs);

  void printBanner();
  void printStatus();

 private:
  void reply(const char* format, ...) __attribute__((format(printf, 2, 3)));
  void printHelp();
  void commandEffect(char* argument, uint32_t nowMs);
  void commandVariant(char* argument, uint32_t nowMs);
  void commandSet(char* name, char* value, uint32_t nowMs);
  void commandKey(char* name, char* holdMs, uint32_t nowMs);
  void commandIr(char* action, char* argument);
  void commandMic(char* argument, uint32_t nowMs);

  Engine& engine_;
  ConsoleHost& host_;
  char line_[96];
  size_t length_;
  bool overflow_;
};

}  // namespace spectrum
