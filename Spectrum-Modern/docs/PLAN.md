# Spectrum-Modern: design and migration plan

This document explains why Spectrum-Modern exists, how it is built and how
it is to be brought into service. It is written for whoever builds,
maintains or extends the device. It also records the reasons behind the main
design decisions, so that later changes can be judged against them. The
wiring is described in [HARDWARE.md](HARDWARE.md) and the remote control in
[REMOTE.md](REMOTE.md).

## 1. Background and aims

The earlier sketches in this repository drive a WS2812B strip from an
ESP32. `Spectrum` samples a line-level audio signal on two ADC pins
(GPIO 34 and 35) and derives a single loudness value by averaging.
`SpectrumBT` receives the audio over Bluetooth (A2DP). Both work as
prototypes, but they share three limitations:

- The analysis produces a single loudness value, so the light cannot tell a
  bass drum from a cymbal.
- The audio has to reach the device through a cable or a Bluetooth link,
  which ties it to one player.
- Once the device is assembled it cannot be operated: every change of
  effect or brightness needs a new upload.

Spectrum-Modern is a complete rewrite that removes these limitations. Its
aims are:

1. to listen to the room through a digital MEMS microphone (INMP441), so that
   the device reacts to any music without a connection to the player;
2. to analyse the sound in the frequency domain and offer the classic effect
   set of hobby colour organs, from three-channel colour flashes to a
   spectrum analyser, implemented anew for the ESP32;
3. to be operated entirely with a low-cost 17-key infrared remote (WAVGAT,
   with the KEYES layout and any other NEC remote as alternatives), and to
   remember its settings across power cycles;
4. to behave like a finished appliance: a predictable start-up, a safe
   current limit, visible feedback for every key press, and diagnostics that
   help the builder find wiring faults.

The firmware is an independent implementation. The effects follow the
behaviour that colour organs have shown for decades (a red, a green and a
blue lamp for bass, middle and treble; level meters; stroboscopes), but no
source code, lookup tables or remote-control codes were taken from other
projects.

### 1.1 Requirements

| ID | Requirement | How it is met |
|----|-------------|---------------|
| R1 | React to music in the room, without a cable | INMP441 I2S microphone; measured noise floor (Section 5.6) |
| R2 | At least ten effects, including the classic colour-organ effects | ten effects with 29 variants (Section 6) |
| R3 | Full control with a 17-key IR remote; no app or network | NEC decoder, two built-in layouts, learn mode |
| R4 | Settings survive a power cycle | checksummed NVS records, saved 5 s after the last change |
| R5 | Smooth animation | 100 frames per second; analysis at 86 frames per second |
| R6 | Light follows sound without a noticeable delay | about 25 to 40 ms from sound to light (Section 4.2) |
| R7 | Safe with a modest power supply | current limit in the LED driver, 2 A by default |
| R8 | Runs on ESP32 and ESP32-S3 with Arduino-ESP32 2.0.x and 3.x | both I2S driver generations; a pin set per chip |
| R9 | Builds in the Arduino IDE and in PlatformIO | `.ino` entry point and `platformio.ini` |
| R10 | Testable without hardware | portable core, host test suite, preview renderer |

### 1.2 Out of scope

Wi-Fi, a web interface, over-the-air updates and LED matrices are not part
of the first version. They would add a network attack surface and a large
amount of code, while the intended use (a strip operated with a remote)
does not need them. Section 9 explains how the architecture leaves room for
them.

## 2. Related work

Before any code was written, GitHub was searched for an existing project
that combines an INMP441 microphone, a WS2812B strip, a colour-organ effect
set and an infrared remote. None combines all four. The closest are listed
below.

| Project | What it offers | What it lacks for this device |
|---------|----------------|-------------------------------|
| [WLED, audio-reactive fork](https://github.com/atuline/WLED) | INMP441 support and many sound-reactive effects | a large Wi-Fi platform with a different effect set |
| [esp32-fft-visualizer](https://github.com/4keles/esp32-fft-visualizer) | ESP32, WS2812B, a 17-key IR remote, host tests | analogue MAX4466 microphone; built around an ST7789 display |
| [ESP32-INMP441-SPECTRUM](https://github.com/jozsefcsiza/ESP32-INMP441-SPECTRUM) | INMP441 with WS2812B | built for an LED matrix and controlled over Bluetooth |
| [NightDriverStrip](https://github.com/rbergen/NightDriverStrip) | audio-reactive effects for WS2812B strips | operated over Wi-Fi |
| [sound-reactive-esp32](https://github.com/ohnoitsalobo/sound-reactive-esp32) | ESP32 firmware for WS2812B strips | analogue audio input through the ADC |
| [ESP32-AudioInI2S](https://github.com/sheaivey/esp32-audioini2s) | I2S MEMS microphone input with FFT analysis | a library without LED output |

The audio-reactive WLED build is the most capable of these, and anyone who
wants Wi-Fi control should consider it. For a device operated only with a
remote, however, a small dedicated firmware is easier to understand, to
test and to tune. That is the gap Spectrum-Modern fills.

## 3. System overview

```mermaid
flowchart LR
  subgraph ESP32
    AUDIO["Audio task, core 0<br/>conditioning, FFT, features"]
    ISR["Pin-change interrupt<br/>edge time stamps"]
    MAIN["Main loop, core 1<br/>NEC decoding, engine, effects"]
    LED["LED driver<br/>FastLED on RMT"]
    NVS[("NVS flash")]
    AUDIO -- "AudioFrame" --> MAIN
    ISR --> MAIN
    MAIN --> LED
    MAIN <--> NVS
  end
  MIC["INMP441 microphone"] -- "I2S, 22.05 kHz" --> AUDIO
  REMOTE["17-key remote"] -. "38 kHz infrared" .-> IRRX["IR receiver"]
  IRRX -- "demodulated signal" --> ISR
  LED -- "800 kHz data" --> STRIP["WS2812B strip"]
```

The microphone delivers samples over I2S to an audio task. This task turns
every 256 samples into an `AudioFrame`: band levels, loudness, a beat counter
and a few other features. The main loop renders the selected effect from the
newest frame 100 times per second. It also decodes the remote, reads the
optional push button and serves a serial console. Settings, the learned
remote and the noise calibration are stored in the NVS partition of the
flash.

## 4. Software architecture

### 4.1 Layers and directories

The code is split into two layers. The portable core contains everything
that decides what the light does: the signal processing, the effects, the
remote decoding and the user-interface logic. It is plain C++11 with no
dependency on Arduino or ESP-IDF, and compiles on any PC. The hardware layer
is small (about 900 lines). It connects the core to the I2S peripheral, the
IR receiver, FastLED and the NVS flash, and it is compiled only for the
ESP32. With this separation the complete signal chain, every effect and the
whole user interface run in unit tests and in a preview renderer exactly as
they run on the device.

| Directory | Contents |
|-----------|----------|
| `src/core` | colours (RGB, HSV), pixel canvas, maths helpers, checksummed records |
| `src/audio` | input conditioning, FFT, audio analyser, the `AudioFrame` handed to the effects |
| `src/input` | NEC decoder, key events, remote layouts and learning, button gestures |
| `src/effects` | the ten effects and their shared building blocks (followers, flash detectors, beat triggers) |
| `src/engine` | settings, the engine that turns inputs into actions, on-strip feedback |
| `src/ui` | serial console |
| `src/hal` | I2S microphone, IR receiver, LED output, NVS storage (ESP32 only) |
| `src/App.cpp` | start-up, the audio task and the main loop (ESP32 only) |
| `test` | host test suite, stub headers for the ESP32 APIs, preview renderer |

### 4.2 Tasks and timing

The firmware runs in two execution contexts.

- **Audio task** (core 0, priority 5). It waits for one hop of 256 stereo
  frames from the I2S DMA (11.6 ms at 22.05 kHz), conditions and analyses
  it, and overwrites a single-slot queue with the newest `AudioFrame`. Four
  DMA buffers of 256 frames hold 46 ms of audio, so a read that comes a few
  tens of milliseconds late loses no samples.
- **Main loop** (core 1, the Arduino `loop`). It reads the IR edges, the
  button and the serial port, takes the newest frame from the queue and
  renders the current effect every 10 ms.

The two contexts share nothing except three FreeRTOS queues: the frame
mailbox, a command queue to the audio task (start a calibration, change the
microphone mode) and a result queue back from it. Neither side ever waits
for the other. A renderer that falls behind simply uses the newest frame,
and the audio task keeps reading even when the LED output is busy. Because
of this decoupling, the analysis can run at 86 frames per second and the
renderer at 100.

The time from a sound to the corresponding light is the sum of the DMA
buffer (11.6 ms), the part of the analysis window a new sound needs to
become visible (roughly one hop), the wait for the next frame (up to 10 ms)
and the transmission to the strip (1.8 ms for 60 pixels). In total this
gives about 25 to 40 ms. Viewers begin to notice sound leading the picture
at about 45 ms (ITU-R BT.1359), so the delay stays below that threshold.

The IR receiver is read by a pin-change interrupt. It only stores a
microsecond time stamp, and the NEC protocol is decoded later in the main
loop. FastLED sends the pixel data through the RMT peripheral and does not
disable interrupts for the duration of a frame, as bit-banged output would.
The time stamps therefore stay accurate while the strip is updated.

### 4.3 Memory and persistence

All large buffers are allocated statically or once at start-up; nothing is
allocated while the device runs. The analyser needs about 25 KB, which is
comfortably within the ESP32's internal RAM.

Three records are kept in NVS: the user settings, the remote keymap and the
noise calibration. Each record carries a magic number, a version, the
payload length and a CRC-32. A record that fails any of these checks is
ignored and defaults are used instead. Loaded settings are also forced into
their valid ranges. As a result, a firmware update that changes a structure
can never load garbage into the device. The settings are written 5 s after
the last change, so holding an arrow key does not cause dozens of flash
writes.

## 5. Signal processing

### 5.1 Input stage

The INMP441 sends 24-bit two's-complement samples, left-aligned in 32-bit
I2S slots. Whether a microphone answers in the left or the right slot
depends on its L/R pin, and some versions of the ESP32 I2S driver swap the
two slots. The input stage therefore always captures both slots. In its
automatic mode it uses whichever slot carries a signal. With two
microphones, one per slot, it mixes them and keeps their levels apart,
which gives a stereo level meter. Each slot passes a first-order high-pass
filter at 20 Hz to remove the DC offset. A slot that delivers the same word
for more than a second is reported as disconnected, because a working
microphone always produces some self-noise.

### 5.2 Analysis frame

The sample rate is 22.05 kHz. A Hann-windowed FFT of 1024 points (46 ms)
is computed every 256 samples (75 % overlap). The resulting resolution of
21.5 Hz per bin separates the kick drum from the bass line. The hop of
11.6 ms is short enough for crisp flashes. A larger FFT would sharpen the
bass but blur the timing; a smaller one would do the opposite. Bands above
10 kHz are not used: they carry little musical energy and add mostly noise
to a room recording.

Levels are expressed in dB relative to a full-scale sine, so a full-scale
sine reads 0 dBFS in every part of the analysis. The power spectrum is
summed into three groups of bands:

| Group | Bands | Used by |
|-------|-------|---------|
| three bands | 30–250 Hz, 250–2000 Hz, 2–10 kHz | the colour-organ effects (red, green, blue) |
| five bands | 30–80, 80–250, 250–1500, 1500–5000 Hz, 5–10 kHz | the five-band stripes |
| 32 bands | logarithmic from 40 Hz to 10 kHz | the spectrum analyser |

Music loses energy towards high frequencies. To compensate, the 32
analyser bands are tilted by +3 dB per octave around 1 kHz, limited to
between −6 and +9 dB. Without the tilt the display would show the bass and
very little else.

### 5.3 Noise gate and automatic gain control

Every band is compared with its calibrated noise floor (Section 5.6). A
band must exceed the floor by 3 dB before it shows any light. Above this
gate an automatic gain control maps the level onto the range 0 to 1. Its
reference follows peaks instantly and falls slowly when the music gets
quieter, so quiet and loud music both use the full range of brightness.
The parameters differ by purpose:

- The 32-band analyser uses one reference for all bands, so the shape of
  the spectrum is kept. Its window is 36 dB and it falls by 4 dB/s.
- The three and five bands have one reference per band, so every colour
  channel reacts to its own accents, as in a classic colour organ. The
  window is 20 dB and the reference falls by 6 dB/s.
- The range is never stretched below 18 dB above the gate. A sound that
  barely clears the noise floor is therefore shown dimly rather than at full
  brightness.

The narrower window of the three and five bands is the result of testing
with synthetic music. With a 30 dB window the middle band of a typical
mix rarely rose far enough above its own average to flash. At 20 dB all
three channels flash on their own accents.

### 5.4 Loudness

The level meters need loudness rather than spectral detail. The RMS level
of each hop is divided by its own running average over about 2 s. A value
of 1 means "as loud as the recent music" and 2 means "twice as loud", up to
a limit of 8. A meter scaled in this way uses its whole length for quiet
background music and for a party alike. Left and right levels are kept
apart for the stereo variant of the meters.

### 5.5 Beat detection

Beats are detected in the kick-drum region, 40 to 150 Hz. The detector
works on the bass level in dB and looks for rises:

1. The bass power is averaged over two hops. Twice the calibrated noise
   power is added before the logarithm is taken. This flattens the random
   fluctuation of a band that carries little more than noise, without
   changing loud levels.
2. The rise is the amount by which the bass level exceeds its own recent
   level (an exponential baseline with a time constant of 80 ms).
3. A beat is accepted when the rise exceeds both an absolute threshold of
   6 dB and the mean plus two standard deviations of the rises observed over
   the last 1.5 s, the bass is at least 6 dB above its noise floor, and at
   least 0.18 s have passed since the previous beat.
4. The rises enter the statistics clipped at the mean plus three standard
   deviations. A single very large onset, such as music starting after
   silence, therefore cannot blind the detector to the following beats.
5. After a reset the detector waits until the analysis window has been
   filled once (four hops). Before that, the window contains the edge of the
   empty buffer rather than sound.

The absolute threshold protects against noise, and the statistical
threshold adapts to busy music. The detector was tuned on test signals:

| Signal (60 s each) | False beats at −60 / −40 / −25 / −10 dBFS |
|--------------------|-------------------------------------------|
| white noise | 0 / 4 / 8 / 12 |
| pink noise | 15 / 21 / 27 / 33 |

On a synthetic song at 120 beats per minute (kick, snare, hi-hat, bass,
chords and a melody over five sections), it finds all 24 kicks and reports
no false beats. Pink noise is the hardest case, because its bass fluctuates
about as strongly as that of real music. It produces between one false beat
every four seconds and one every two seconds. This is acceptable, since
steady noise is not the normal input. The refractory time of 0.18 s limits
the rate to 5.5 beats per second (330 beats per minute), well above any
danceable tempo.

### 5.6 Noise calibration

A room is never silent. Ventilation, traffic and the microphone's own noise
would otherwise make the lights flicker between songs. Holding key **0** on
the remote (or the console command `calibrate`) measures the room for three
seconds and stores the result as the noise floor of every band. The
measurement is rejected as too loud above −50 dBFS (about 70 dB SPL for an
INMP441), which means music or speech was present. It is rejected as
missing below −125 dBFS, which means the microphone delivered digital
silence. In both cases the previous calibration stays in use. Before the
first calibration a conservative default is used: white noise at
−75 dBFS with extra energy below 200 Hz, as is typical for rooms.

## 6. Effects

Every effect has variants (selected with **#**) and up to two adjustable
parameters on the arrow keys. All effects share a background glow: unlit
pixels can glow faintly, so the strip never goes completely dark between
accents. Switching effects or variants crossfades over 350 ms.

| # | Name | Variants | Left/right | Up/down | Behaviour |
|---|------|----------|------------|---------|-----------|
| 1 | `vu` | center, edges, single | smooth | gain | level meter from green to red with a falling peak dot |
| 2 | `vu-rainbow` | center, edges, single | smooth | speed | level meter in a moving rainbow |
| 3 | `stripes5` | classic, bands | smooth | sens | five segments; classic: treble–middle–bass–middle–treble, bands: five bands |
| 4 | `stripes3` | flash, level | smooth | sens | three segments red, green, blue; flash on accents or follow the level |
| 5 | `flash` | all, low, mid, high, mix | smooth | sens | the whole strip flashes in the mixed band colours, one band, or a colour that follows the tonal balance |
| 6 | `strobe` | steady, beat, beat-color | soft | rate (steady) / sens (beat) | 1 to 10 flashes per second, or one flash per beat |
| 7 | `ambient` | solid, fade, rainbow | hue / cycle / flow | sat / sat / density | calm light, independent of the sound |
| 8 | `running` | all, low, mid, high | speed | sens | accents travel from the centre to both ends |
| 9 | `spectrum` | center, linear | spread | hue | 32-band spectrum analyser stretched over the strip |
| 10 | `ripples` | random, center | speed | sens | every beat drops a ring of light that runs outwards and fades |

The colour-organ effects (3, 4, 5 and 8) treat each band like one lamp of a
classic three-channel colour organ: bass red, middle green, treble blue. A
lamp flashes when its band rises clearly above its own average of the last
0.4 s. How far above is set by **sens**, and how fast the lamp then fades is
set by **smooth**. Because each lamp is judged against its own history, a
quiet hi-hat still flashes the blue lamp during a loud bass line.

The stroboscope is limited to 10 flashes per second. Flashing light between
roughly 3 and 30 Hz can trigger seizures in people with photosensitive
epilepsy; [HARDWARE.md](HARDWARE.md#safety) repeats this warning.

## 7. User interface

The remote is the main control; [REMOTE.md](REMOTE.md) gives the complete
key map and the code tables. In short: the digits select the ten effects,
**#** steps through the variants, the arrows adjust the effect's two
parameters, **\*** switches the light on and off, **OK** opens a second
layer for brightness and background glow, and holding **0** calibrates the
noise floor.

The strip is the device's only display, so every key press is answered on
it. A short bar shows a parameter while it changes, dots show the number of
the selected effect or variant, and pulses report the result of a
calibration (green: done, orange: too loud, red: no microphone signal). A
blinking red first pixel warns that the microphone delivers no data.

An optional push button (the BOOT button of most boards) works without the
remote: a click selects the next effect, a double click switches the light
on or off, and a long press calibrates. A serial console at 115200 baud
offers every function of the remote plus diagnostics. The `help` command
lists all commands.

## 8. Verification

### 8.1 What has been verified

The portable core is checked on a PC with a dependency-free test suite of
112 tests (`make -C test check`):

- **Core**: colour conversion, canvas operations, CRC-32 against the
  standard check value, record handling, detection of single-bit errors.
- **Audio**: the FFT against a direct DFT; band layout, level accuracy for
  tones, silence and room noise; loudness and stereo loudness; spectral
  balance; beat detection on the synthetic song and on steady noise;
  calibration; slot detection, DC removal and dead-bus detection in the
  input stage; and the complete chain from I2S words to features.
- **Input**: NEC frames, repeat codes, extended addresses, timing
  tolerances, both built-in layouts, learning, key events and button
  gestures.
- **Effects**: every effect at many strip lengths and at the extremes of
  every parameter, with guard pixels to catch writes outside the strip;
  darkness in silence, reaction to music, determinism, and the 10 Hz limit
  of the stroboscope.
- **Engine and console**: every key and command, power fades, the settings
  layer and its timeout, arrow repetition, save debouncing, crossfades,
  calibration and learning feedback.

The same suite also runs under AddressSanitizer and
UndefinedBehaviorSanitizer. Every source file is compiled as C++11, C++17
and C++23 (`gnu++2b`), with strict warnings treated as errors. The ESP32
layer is compiled against stub headers that declare the real Arduino-ESP32,
ESP-IDF, FreeRTOS, FastLED and Preferences APIs. This is done in eight configurations: both I2S driver generations,
ESP32 and ESP32-S3, C++11 and C++17. In addition, the I2S code was compiled
against the real driver headers of ESP-IDF 4.4 (legacy driver) and of the
current ESP-IDF development branch (standard driver).

`make -C test preview` renders every effect for 16 seconds of synthetic
music into PNG images, through the same chain as the device. The images
were inspected for each effect: the meters pulse with the kick drum, the
colour organs separate kick, snare and hi-hat into their colours, and the
ripples start on the beats.

### 8.2 What remains to be verified on hardware

The development environment had no access to the ESP32 toolchain, so the
firmware has not yet been compiled for or run on a real board. Bring-up
(milestone M1 below) must therefore confirm:

1. a clean build with Arduino-ESP32 2.0.x and 3.x, for ESP32 and ESP32-S3;
2. the I2S slot assignment of the real INMP441 (`audio` shows which slot
   is used);
3. reception of the actual WAVGAT remote (`ir monitor on` prints the codes;
   see [REMOTE.md](REMOTE.md));
4. the colour order of the strip and the current limit, measured with an
   ammeter at full white;
5. the processing load of the audio task (`audio` reports it; it should
   stay well below 50 %);
6. stable operation over several hours of music.

## 9. Plan of work

| Milestone | Content | Status |
|-----------|---------|--------|
| M0 | Design, portable core, ESP32 layer, host tests, documentation | done |
| M1 | Bring-up on hardware: build, wiring, the checks of Section 8.2 | next |
| M2 | Tuning with real music in real rooms: thresholds, default parameters | after M1 |
| M3 | Optional extensions (below) | open |

The architecture leaves room for several extensions. The first two need
only a new input or output in the hardware layer; the last two extend the
core:

- a Wi-Fi access point with a small web page that issues the same commands
  as the serial console;
- an analogue line input or Bluetooth audio (as in `SpectrumBT`) as an
  alternative to the microphone, feeding the same analyser;
- tempo estimation from the beat intervals, for effects that move in time
  with the music;
- support for LED matrices through a two-dimensional canvas.

## 10. Risks

| Risk | Consequence | Mitigation |
|------|-------------|------------|
| No hardware build yet | compile errors on first build | HAL checked against the real IDF headers and with stubs in eight configurations; M1 begins with the build |
| Remotes sold under the same name differ | keys do nothing | second built-in layout, learn mode, `ir monitor` |
| 3.3 V data signal on a 5 V strip | flicker, wrong colours | level shifter in the reference wiring |
| Power supply too small | brown-outs, resets | current limit in the firmware; supply sizing in [HARDWARE.md](HARDWARE.md) |
| Microphone inside a closed enclosure | dull, delayed response | mounting advice in [HARDWARE.md](HARDWARE.md) |
| Photosensitive viewers | seizures | 10 Hz limit; warning in the documentation |
