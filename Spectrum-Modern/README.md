# Spectrum-Modern

Spectrum-Modern is sound-reactive lighting firmware for the ESP32. A digital
INMP441 microphone listens to the room. The firmware analyses the sound in
real time and drives a 5 V WS2812B LED strip with ten effects, ranging from
a classic three-channel colour organ to a 32-band spectrum analyser. A
cheap 17-key infrared remote selects and adjusts the effects, and the
settings survive a power cycle. No app, network or cable to the music
player is needed.

![Simulated output of the ten effects](docs/images/overview.png)

*Simulated output of the ten effects (first variant of each) for 16 seconds
of synthetic music, produced by `make -C test preview`. Time runs
downwards at 50 rows per second, and each column is the 60-pixel strip. The
bar on the left marks the sections of the music; next to it, the three
analysed bands are shown in red, green and blue, with every detected beat
as a white line.*

## Features

- **Ten effects with 29 variants**: level meters, five-band and three-band
  colour-organ stripes, colour flashes, a stroboscope, ambient light,
  running lights, a spectrum analyser and beat-driven ripples.
- **Frequency analysis**: a 1024-point FFT every 11.6 ms, with three, five
  and 32 frequency bands, beat detection and automatic gain control. Quiet
  background music and a loud party both use the full brightness range.
- **Noise calibration**: a three-second measurement of the room noise
  keeps the lights calm between songs.
- **Remote control**: WAVGAT and KEYES layouts built in, any other NEC
  remote can be taught. Every key press is confirmed on the strip.
- **Safe defaults**: a configurable current limit (2 A by default), a
  stroboscope limited to 10 Hz, and checksummed settings that fall back to
  defaults if they are damaged.
- **ESP32 and ESP32-S3**, Arduino-ESP32 core 2.0.x and 3.x, Arduino IDE or
  PlatformIO.
- **Tested on a PC**: 112 unit tests, sanitizer builds and an effect
  preview renderer that runs the full firmware chain.

## Hardware

| Part | Default connection (classic ESP32) |
|------|------------------------------------|
| ESP32 development board, or ESP32-S3 | |
| INMP441 I2S microphone | SCK → GPIO 26, WS → GPIO 25, SD → GPIO 33, L/R → GND, VDD → 3V3 |
| WS2812B strip, 5 V, 60 pixels | DIN ← GPIO 23 through a 74AHCT125 level shifter and 330 Ω |
| IR receiver (VS1838B or TSOP38238) | OUT → GPIO 27, VCC → 3V3 |
| 17-key NEC remote (WAVGAT or KEYES) | |
| 5 V power supply, 3 A or more | strip and board, common ground |

The [hardware guide](docs/HARDWARE.md) gives the complete wiring, the
ESP32-S3 pins, the power budget, a step-by-step first start and a
troubleshooting table. **Read its safety notes before using the
stroboscope.**

## Building and flashing

Pins, strip length and limits are set in [`src/Config.h`](src/Config.h).
Each value can also be overridden with a `-D` flag.

### Arduino IDE

1. Install the **esp32** board package by Espressif (version 2.0.x or 3.x)
   with the Boards Manager, and the **FastLED** library (3.7 or later) with
   the Library Manager.
2. Open `Spectrum-Modern/Spectrum-Modern.ino`. The IDE compiles the `src`
   folder together with the sketch.
3. Select your board (for example *ESP32 Dev Module* or *ESP32S3 Dev
   Module*) and its port, then upload.
4. Open the serial monitor at 115200 baud and type `help`.

### PlatformIO

```bash
cd Spectrum-Modern
pio run -e esp32dev -t upload
pio device monitor
```

Use `-e esp32-s3` for an ESP32-S3 DevKitC-1. Other settings can be changed
per environment in [`platformio.ini`](platformio.ini), for example
`build_flags = ${env.build_flags} -D LED_COUNT=144`.

## Operation

| Key | Effect layer | Global layer (after **OK**) |
|-----|--------------|-----------------------------|
| **1** … **9**, **0** | select effect 1 … 10 | select effect, back to effect layer |
| **\*** | light on or off | light on or off |
| **#** | next variant | next variant |
| **◀** **▶** | first effect parameter | background glow |
| **▲** **▼** | second effect parameter | brightness |
| **OK** | open the global layer | back to the effect layer |
| hold **0** | measure the room noise (keep the room quiet) | |

After installation, hold **0** for 1.5 s in a quiet room once, so the
firmware learns the room's noise floor. The [remote guide](docs/REMOTE.md)
explains every key, the meaning of the indicators on the strip, how to
check or teach a remote, and all console commands.

## Effects

| Key | Name | What it shows |
|-----|------|---------------|
| 1 | `vu` | loudness as a green-to-red bar with a falling peak |
| 2 | `vu-rainbow` | loudness as a bar in moving rainbow colours |
| 3 | `stripes5` | five segments flashing with their frequency bands |
| 4 | `stripes3` | three segments: bass red, middle green, treble blue |
| 5 | `flash` | the whole strip flashes in the colours of the bands |
| 6 | `strobe` | stroboscope, at a fixed rate or on the beat |
| 7 | `ambient` | calm light independent of the sound: one colour, a slow fade or a rainbow |
| 8 | `running` | accents run from the centre to both ends |
| 9 | `spectrum` | 32-band spectrum analyser |
| 0 | `ripples` | every beat drops a ring of light that runs outwards |

## Development

The firmware is split into a portable core, which contains all of the logic,
and a thin ESP32 layer. The core builds and runs on a PC, so most changes
can be tested without hardware. Only `make` and a C++ compiler are needed:

```bash
make -C Spectrum-Modern/test
```

```bash
make -C Spectrum-Modern/test check
```

```bash
make -C Spectrum-Modern/test preview
```

The first command runs the unit tests. The second adds builds with
AddressSanitizer and UndefinedBehaviorSanitizer, compiles every file as
C++11, C++17 and C++23, and checks the ESP32 layer against stub headers for
both I2S driver generations and both chip families. The third renders every
effect for a piece of synthetic music into PNG images in
`test/build/previews`.

```
Spectrum-Modern/
├── Spectrum-Modern.ino   Arduino entry point
├── platformio.ini        PlatformIO environments (ESP32, ESP32-S3)
├── src/
│   ├── Config.h          pins, strip length, limits
│   ├── App.cpp           start-up, audio task, main loop (ESP32)
│   ├── core/             colours, canvas, maths, checksummed records
│   ├── audio/            input conditioning, FFT, analyser
│   ├── input/            NEC decoder, remote layouts, button
│   ├── effects/          the ten effects
│   ├── engine/           settings, key handling, on-strip feedback
│   ├── ui/               serial console
│   └── hal/              I2S microphone, IR receiver, LEDs, NVS (ESP32)
├── test/                 unit tests, ESP32 stub headers, preview renderer
└── docs/                 design plan, hardware and remote guides
```

## Documentation

- [Design and migration plan](docs/PLAN.md): aims, architecture, signal
  processing, verification and the plan of work.
- [Hardware guide](docs/HARDWARE.md): parts, wiring, power, first start and
  troubleshooting.
- [Remote control](docs/REMOTE.md): keys, indicators, layouts, learning and
  the serial console.

## Status

Version 1.0.0. The firmware has passed its PC test suite, the sanitizer
builds and the ESP32 syntax checks. It has not yet been built with the ESP32
toolchain or run on a board. Section 8.2 of the [plan](docs/PLAN.md) lists
what the first hardware test has to confirm.
