#include "App.h"

#if defined(ARDUINO_ARCH_ESP32)

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "Config.h"
#include "audio/AudioAnalyzer.h"
#include "audio/InputConditioner.h"
#include "core/Persist.h"
#include "effects/EffectList.h"
#include "engine/Engine.h"
#include "esp_idf_version.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "hal/I2sMicrophone.h"
#include "hal/IrReceiver.h"
#include "hal/LedDriver.h"
#include "hal/NvsStorage.h"
#include "input/Button.h"
#include "input/NecDecoder.h"
#include "input/RemoteInput.h"
#include "input/RemoteKeymap.h"
#include "ui/Console.h"

#if ESP_IDF_VERSION_MAJOR >= 5
#include "esp_random.h"
#else
#include "esp_system.h"
#endif

namespace spectrum {

namespace {

// ------------------------------------------------------------ persistence

const char* const kSettingsKey = "settings";
const char* const kKeymapKey = "remote";
const char* const kNoiseKey = "noise";
const uint32_t kKeymapMagic = 0x4D4B5249u;  // "IRKM"
const uint16_t kKeymapVersion = 1;
const uint32_t kNoiseMagic = 0x53494F4Eu;  // "NOIS"
const uint16_t kNoiseVersion = 1;

struct NoiseRecord {
  float sampleRate;  // a profile is only valid for the rate it was measured at
  NoiseProfile profile;
};

// ------------------------------------------------- audio task messages

enum class AudioCommandType : uint8_t { Calibrate, SetMicMode, SetNoiseProfile, ResetNoiseProfile };

struct AudioCommand {
  AudioCommandType type;
  MicMode micMode;
  float seconds;
  NoiseProfile profile;
};

struct AudioStats {
  float slotDb[2];
  uint8_t slots;
  bool busActive;
  bool microphoneReady;
  uint32_t hops;
  uint32_t shortReads;
  uint32_t busyMicros;  // processing time of the last second
  uint32_t loadPercent;
};

const uint32_t kAudioTaskStack = 6144;
const UBaseType_t kAudioTaskPriority = 5;
const BaseType_t kAudioTaskCore = 0;

// ------------------------------------------------------------- objects

EffectList gEffects;
Engine gEngine(gEffects);
LedDriver gLeds;
Rgb gPixels[LED_COUNT];
NvsStorage gStorage;

AudioAnalyzer gAnalyzer;  // used only by the audio task after setup
InputConditioner gConditioner;
I2sMicrophone gMicrophone;
int32_t gRawBuffer[kHopSize * 2];
float gMonoBuffer[kHopSize];

QueueHandle_t gFrameQueue = nullptr;    // AudioFrame, one slot, overwritten
QueueHandle_t gCommandQueue = nullptr;  // AudioCommand
QueueHandle_t gResultQueue = nullptr;   // CalibrationResult
portMUX_TYPE gStatsLock = portMUX_INITIALIZER_UNLOCKED;
AudioStats gStats;

IrReceiver gIrReceiver;
NecDecoder gNecDecoder;
RemoteKeymap gKeymap;
RemoteInput gRemoteInput;
Button gButton;
bool gIrMonitor = false;

AudioFrame gFrame;
uint8_t gAppliedMicMode = 0;
uint32_t gLastRenderMs = 0;
uint32_t gFramesThisSecond = 0;
uint32_t gFps = 0;
uint32_t gFpsWindowMs = 0;

// ------------------------------------------------------- persistence I/O

void saveSettings() {
  const SettingsData& settings = gEngine.settings();
  if (!saveRecord(gStorage, kSettingsKey, kSettingsMagic, kSettingsVersion, &settings, sizeof(settings))) {
    Serial.println("warning: settings could not be saved");
  }
  gEngine.markSaved();
}

void saveKeymap() {
  const RemoteKeymapData& data = gKeymap.data();
  saveRecord(gStorage, kKeymapKey, kKeymapMagic, kKeymapVersion, &data, sizeof(data));
}

void saveNoise(const NoiseProfile& profile) {
  NoiseRecord record;
  record.sampleRate = static_cast<float>(MIC_SAMPLE_RATE);
  record.profile = profile;
  saveRecord(gStorage, kNoiseKey, kNoiseMagic, kNoiseVersion, &record, sizeof(record));
}

void sendAudioCommand(const AudioCommand& command) {
  if (gCommandQueue != nullptr) xQueueSend(gCommandQueue, &command, pdMS_TO_TICKS(20));
}

// ------------------------------------------------------------ audio task

void handleAudioCommand(const AudioCommand& command) {
  switch (command.type) {
    case AudioCommandType::Calibrate:
      gAnalyzer.startCalibration(command.seconds);
      break;
    case AudioCommandType::SetMicMode:
      gConditioner.setMode(command.micMode);
      gAnalyzer.reset();
      break;
    case AudioCommandType::SetNoiseProfile:
      gAnalyzer.setNoiseProfile(command.profile);
      break;
    case AudioCommandType::ResetNoiseProfile:
      gAnalyzer.setNoiseProfile(gAnalyzer.defaultNoiseProfile());
      break;
  }
}

void audioTask(void*) {
  AudioFrame frame;
  clearFrame(frame);
  uint32_t windowStart = micros();
  uint32_t busy = 0;
  for (;;) {
    AudioCommand command;
    while (xQueueReceive(gCommandQueue, &command, 0) == pdTRUE) handleAudioCommand(command);

    // Collect one hop. Without a working bus, produce silent frames at the
    // normal rate so that the lights and the fault indicator keep running.
    size_t frames = 0;
    if (gMicrophone.ready()) {
      while (frames < kHopSize) {
        const size_t got = gMicrophone.read(gRawBuffer + 2 * frames, kHopSize - frames, 50);
        if (got == 0) break;
        frames += got;
      }
    }
    if (frames < kHopSize) {
      memset(gRawBuffer + 2 * frames, 0, (kHopSize - frames) * 2 * sizeof(int32_t));
      if (!gMicrophone.ready()) vTaskDelay(pdMS_TO_TICKS(12));
    }

    const uint32_t started = micros();
    float rmsLeft = 0.0f;
    float rmsRight = 0.0f;
    gConditioner.process(gRawBuffer, kHopSize, gMonoBuffer, rmsLeft, rmsRight);
    const bool busOk = gMicrophone.ready() && frames == kHopSize && gConditioner.busActive();
    gAnalyzer.processHop(gMonoBuffer, rmsLeft, rmsRight, busOk ? MicStatus::Ok : MicStatus::NoSignal, frame);
    xQueueOverwrite(gFrameQueue, &frame);

    CalibrationResult result;
    if (gAnalyzer.takeCalibrationResult(result)) xQueueSend(gResultQueue, &result, 0);
    busy += micros() - started;

    portENTER_CRITICAL(&gStatsLock);
    gStats.slotDb[0] = gConditioner.slotLevelDb(0);
    gStats.slotDb[1] = gConditioner.slotLevelDb(1);
    gStats.slots = gConditioner.activeSlots();
    gStats.busActive = busOk;
    gStats.microphoneReady = gMicrophone.ready();
    gStats.hops = gStats.hops + 1;
    if (frames < kHopSize) gStats.shortReads = gStats.shortReads + 1;
    const uint32_t window = micros() - windowStart;
    if (window >= 1000000u) {
      gStats.busyMicros = busy;
      gStats.loadPercent = static_cast<uint32_t>((static_cast<uint64_t>(busy) * 100u) / window);
      busy = 0;
      windowStart = micros();
    }
    portEXIT_CRITICAL(&gStatsLock);
  }
}

// ---------------------------------------------------------- console host

class FirmwareConsoleHost : public ConsoleHost {
 public:
  void write(const char* text) override { Serial.print(text); }

  void reboot() override {
    if (gEngine.dirty()) saveSettings();
    Serial.flush();
    delay(100);
    ESP.restart();
  }

  void factoryReset() override {
    gStorage.erase(kSettingsKey);
    gStorage.erase(kKeymapKey);
    gStorage.erase(kNoiseKey);
    gEngine.resetSettings(millis());
    gKeymap = RemoteKeymap();
    gKeymap.setLayout(static_cast<RemoteLayout>(REMOTE_LAYOUT));
    AudioCommand command;
    memset(&command, 0, sizeof(command));
    command.type = AudioCommandType::ResetNoiseProfile;
    sendAudioCommand(command);
    saveSettings();
  }

  void saveNow() override {
    saveSettings();
    saveKeymap();
  }

  void setIrMonitor(bool on) override { gIrMonitor = on; }
  bool irMonitor() const override { return gIrMonitor; }

  void irLearn(bool start) override {
    if (start) {
      gKeymap.startLearning();
    } else {
      gKeymap.cancelLearning();
    }
  }

  void irClear() override {
    gKeymap.clearLearned();
    saveKeymap();
  }

  bool irSetLayout(RemoteLayout layout) override {
    if (layout == RemoteLayout::Learned && !gKeymap.learnedComplete()) return false;
    gKeymap.setLayout(layout);
    saveKeymap();
    return true;
  }

  RemoteLayout irLayout() const override { return gKeymap.layout(); }

  void describeAudio(char* buffer, size_t size) override {
    AudioStats stats;
    portENTER_CRITICAL(&gStatsLock);
    stats = gStats;
    portEXIT_CRITICAL(&gStatsLock);
    const AudioFrame& f = gFrame;
    snprintf(buffer, size,
             "level %d dBFS | slots L %d R %d dBFS, using %s%s | bus %s | %s | low %d%% mid %d%% high %d%% | "
             "beats %u | load %u%%",
             static_cast<int>(f.levelDb), static_cast<int>(stats.slotDb[0]), static_cast<int>(stats.slotDb[1]),
             (stats.slots & 1) ? "L" : "", (stats.slots & 2) ? "R" : "",
             stats.microphoneReady ? (stats.busActive ? "ok" : "no data") : "not started",
             f.silent ? "silent" : "sound", static_cast<int>(f.bands3[kLow] * 100.0f),
             static_cast<int>(f.bands3[kMid] * 100.0f), static_cast<int>(f.bands3[kHigh] * 100.0f),
             static_cast<unsigned>(f.beatCount), static_cast<unsigned>(stats.loadPercent));
  }

  void describeSystem(char* buffer, size_t size) override {
    snprintf(buffer, size,
             "firmware %s | %s %u MHz | heap %u KB free | uptime %lu s | %u LEDs on GPIO%d | "
             "mic SCK%d WS%d SD%d @ %d Hz | IR GPIO%d | %u fps | IR edges lost %u",
             SPECTRUM_FIRMWARE_VERSION, ESP.getChipModel(), static_cast<unsigned>(ESP.getCpuFreqMHz()),
             static_cast<unsigned>(ESP.getFreeHeap() / 1024u), static_cast<unsigned long>(millis() / 1000u),
             static_cast<unsigned>(LED_COUNT), LED_PIN, MIC_SCK_PIN, MIC_WS_PIN, MIC_SD_PIN, MIC_SAMPLE_RATE,
             IR_PIN, static_cast<unsigned>(gFps), static_cast<unsigned>(gIrReceiver.dropped()));
  }
};

FirmwareConsoleHost gConsoleHost;
Console gConsole(gEngine, gConsoleHost);

// ---------------------------------------------------------------- inputs

void onNecFrame(const NecFrame& frame, uint32_t nowMs) {
  if (gIrMonitor && !frame.repeat) {
    Serial.printf("ir: address 0x%04X command 0x%02X\r\n", frame.address, frame.command);
  }
  if (gKeymap.learning()) {
    const LearnResult result = gKeymap.learn(frame.address, frame.command, frame.repeat);
    if (result == LearnResult::Ignored) return;
    gEngine.onLearnResult(result, nowMs);
    if (result == LearnResult::Duplicate) {
      Serial.println("learn: this code is already used, press the next key");
    } else if (result == LearnResult::Finished) {
      saveKeymap();
      Serial.println("learn: done, the learned remote is active");
    } else {
      Serial.printf("learn: stored, now press '%s'\r\n", keyName(gKeymap.expectedKey()));
    }
    return;
  }
  const Key key = frame.repeat ? Key::None : gKeymap.lookup(frame.address, frame.command);
  gRemoteInput.onFrame(key, frame.repeat, nowMs);
}

void pollInputs(uint32_t nowMs) {
  uint32_t edge;
  NecFrame frame;
  while (gIrReceiver.pop(edge)) {
    if (gNecDecoder.feed(edge, frame)) onNecFrame(frame, nowMs);
  }
  gRemoteInput.update(nowMs);
  KeyEvent event;
  while (gRemoteInput.takeEvent(event)) gEngine.handleKey(event, nowMs);

  if (BUTTON_PIN >= 0) {
    const bool level = digitalRead(BUTTON_PIN) == HIGH;
    const bool pressed = BUTTON_ACTIVE_LOW ? !level : level;
    gEngine.handleButton(gButton.update(pressed, nowMs), nowMs);
  }

  while (Serial.available() > 0) gConsole.feed(static_cast<char>(Serial.read()), nowMs);
}

// ---------------------------------------------- audio <-> engine glue

void exchangeWithAudioTask(uint32_t nowMs) {
  xQueuePeek(gFrameQueue, &gFrame, 0);

  if (gEngine.takeCalibrationRequest()) {
    AudioCommand command;
    memset(&command, 0, sizeof(command));
    command.type = AudioCommandType::Calibrate;
    command.seconds = static_cast<float>(CALIBRATION_SECONDS);
    sendAudioCommand(command);
    Serial.println("calibration: measuring the room noise, please keep quiet");
  }

  CalibrationResult result;
  if (xQueueReceive(gResultQueue, &result, 0) == pdTRUE) {
    gEngine.onCalibrationResult(result.status, nowMs);
    switch (result.status) {
      case CalibrationStatus::Ok:
        saveNoise(result.profile);
        Serial.printf("calibration: done, noise floor %d dBFS\r\n", static_cast<int>(result.profile.levelDb));
        break;
      case CalibrationStatus::TooLoud:
        Serial.println("calibration: too loud (music or speech?), previous calibration kept");
        break;
      case CalibrationStatus::NoSignal:
        Serial.println("calibration: no signal from the microphone, check the wiring");
        break;
    }
  }

  const uint8_t micMode = gEngine.settings().micMode;
  if (micMode != gAppliedMicMode) {
    AudioCommand command;
    memset(&command, 0, sizeof(command));
    command.type = AudioCommandType::SetMicMode;
    command.micMode = static_cast<MicMode>(micMode);
    sendAudioCommand(command);
    gAppliedMicMode = micMode;
  }
}

// ----------------------------------------------------------------- setup

void loadPersistentState(SettingsData& settings) {
  if (!loadRecord(gStorage, kSettingsKey, kSettingsMagic, kSettingsVersion, &settings, sizeof(settings))) {
    makeDefaultSettings(settings, gEffects);
    Serial.println("settings: defaults");
  }
  RemoteKeymapData keymap;
  if (loadRecord(gStorage, kKeymapKey, kKeymapMagic, kKeymapVersion, &keymap, sizeof(keymap))) {
    gKeymap.setData(keymap);
  } else {
    gKeymap.setLayout(static_cast<RemoteLayout>(REMOTE_LAYOUT));
  }
  NoiseRecord noise;
  if (loadRecord(gStorage, kNoiseKey, kNoiseMagic, kNoiseVersion, &noise, sizeof(noise)) &&
      noise.sampleRate == static_cast<float>(MIC_SAMPLE_RATE)) {
    gAnalyzer.setNoiseProfile(noise.profile);
    Serial.printf("noise floor: %d dBFS (calibrated)\r\n", static_cast<int>(noise.profile.levelDb));
  } else {
    Serial.println("noise floor: default (hold 0 on the remote to calibrate)");
  }
}

}  // namespace

void appSetup() {
  Serial.begin(SERIAL_BAUD);
  delay(50);
  Serial.println();
  Serial.printf("Spectrum-Modern %s\r\n", SPECTRUM_FIRMWARE_VERSION);

  if (STATUS_LED_PIN >= 0) pinMode(STATUS_LED_PIN, OUTPUT);
  if (BUTTON_PIN >= 0) pinMode(BUTTON_PIN, BUTTON_ACTIVE_LOW ? INPUT_PULLUP : INPUT_PULLDOWN);

  gLeds.begin();
  gEffects.begin(LED_COUNT);
  gStorage.begin("spectrum");
  gAnalyzer.begin(static_cast<float>(MIC_SAMPLE_RATE));
  gConditioner.begin(static_cast<float>(MIC_SAMPLE_RATE));
  clearFrame(gFrame);

  SettingsData settings;
  loadPersistentState(settings);
  const uint32_t now = millis();
  gEngine.begin(LED_COUNT, settings, now);
  gEngine.seedRandom(esp_random());
  gAppliedMicMode = gEngine.settings().micMode;
  gConditioner.setMode(static_cast<MicMode>(gAppliedMicMode));

  if (!gMicrophone.begin(MIC_SCK_PIN, MIC_WS_PIN, MIC_SD_PIN, MIC_SAMPLE_RATE)) {
    Serial.println("error: I2S microphone could not be started, check the pins in Config.h");
  }
  memset(&gStats, 0, sizeof(gStats));
  gFrameQueue = xQueueCreate(1, sizeof(AudioFrame));
  gCommandQueue = xQueueCreate(4, sizeof(AudioCommand));
  gResultQueue = xQueueCreate(2, sizeof(CalibrationResult));
  xTaskCreatePinnedToCore(audioTask, "audio", kAudioTaskStack, nullptr, kAudioTaskPriority, nullptr, kAudioTaskCore);

  gIrReceiver.begin(IR_PIN);

  gConsole.printBanner();
  gConsole.printStatus();
  gLastRenderMs = now;
  gFpsWindowMs = now;
}

void appLoop() {
  const uint32_t now = millis();
  pollInputs(now);
  exchangeWithAudioTask(now);
  gEngine.setLearning(gKeymap.learning(), gKeymap.learnIndex());

  if (now - gLastRenderMs >= FRAME_INTERVAL_MS) {
    gLastRenderMs = now;
    Canvas canvas(gPixels, LED_COUNT);
    gEngine.render(gFrame, now, canvas);
    gLeds.show(gPixels, gEngine.outputBrightness());
    ++gFramesThisSecond;
  }
  if (now - gFpsWindowMs >= 1000) {
    gFps = gFramesThisSecond;
    gFramesThisSecond = 0;
    gFpsWindowMs = now;
  }

  if (STATUS_LED_PIN >= 0) digitalWrite(STATUS_LED_PIN, gEngine.statusLed(now) ? HIGH : LOW);
  if (gEngine.takeSaveRequest(now)) saveSettings();

  // Sleep until the next frame is due; the IR edges wait in their buffer.
  const uint32_t elapsed = millis() - gLastRenderMs;
  if (elapsed + 1 < FRAME_INTERVAL_MS) vTaskDelay(1);
}

}  // namespace spectrum

#else  // not ARDUINO_ARCH_ESP32: the host tests link the portable code only

namespace spectrum {
void appSetup() {}
void appLoop() {}
}  // namespace spectrum

#endif
