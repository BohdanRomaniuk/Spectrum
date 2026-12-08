# Hardware guide

This guide describes the parts, the wiring and the first start of a
Spectrum-Modern light. The reference design uses a classic ESP32 development
board. Pin assignments for the ESP32-S3 are given alongside. Every pin can
be changed in `src/Config.h` or with `-D` flags in `platformio.ini`.

## Safety

> **Photosensitivity warning.** Flashing light between roughly 3 and 30 Hz
> can trigger seizures in people with photosensitive epilepsy. The
> stroboscope (effect 6) and the beat-driven effects flash rapidly. The
> firmware limits the stroboscope to 10 flashes per second, but this does
> not make it safe for everyone. Do not use the flashing effects where
> people who may be affected can see them, and warn your guests.

A strip of 60 pixels can draw more than 3 A at 5 V. Use a power supply with
short-circuit protection, wires rated for the current, and connectors that
do not get warm in use.

## Parts

| Part | Notes |
|------|-------|
| ESP32 development board | ESP32-DevKitC, NodeMCU-32S or another WROOM-32 board; or an ESP32-S3-DevKitC-1 |
| INMP441 microphone module | digital I2S output, powered from 3.3 V; a second module gives a stereo level meter |
| WS2812B strip, 5 V | 60 pixels by default (`LED_COUNT`); any length works |
| IR receiver, 38 kHz | VS1838B, TSOP38238 or a receiver module such as the KY-022 |
| 17-key NEC remote | WAVGAT (default layout) or KEYES; other NEC remotes can be taught |
| 74AHCT125 level shifter | raises the 3.3 V data signal to 5 V; a 74HCT125, 74HCT245 or SN74AHCT1G125 also works, a plain 74HC part does not |
| 330 Ω resistor | in series with the strip's data input |
| 1000 µF electrolytic capacitor, ≥ 6.3 V | across the strip's supply where the power enters |
| 100 nF ceramic capacitors | supply decoupling at the level shifter and the IR receiver |
| 5 V power supply | 3 A or more for the default settings; see [Power budget](#power-budget) |
| Push button (optional) | the BOOT button on the board serves the same purpose |

## Wiring

### Signal connections

| Signal | Device pin | ESP32 | ESP32-S3 | `Config.h` |
|--------|------------|-------|----------|------------|
| LED data | strip DIN, through the level shifter and 330 Ω | GPIO 23 | GPIO 5 | `LED_PIN` |
| I2S bit clock | INMP441 SCK | GPIO 26 | GPIO 12 | `MIC_SCK_PIN` |
| I2S word select | INMP441 WS | GPIO 25 | GPIO 11 | `MIC_WS_PIN` |
| I2S data | INMP441 SD | GPIO 33 | GPIO 10 | `MIC_SD_PIN` |
| IR receiver output | OUT | GPIO 27 | GPIO 13 | `IR_PIN` |
| Push button | to GND | GPIO 0 (BOOT) | GPIO 0 (BOOT) | `BUTTON_PIN` |
| Status LED | on the board | GPIO 2 | none | `STATUS_LED_PIN` |

The pins avoid the flash pins and the strapping pins that must have a
defined level at reset. The two exceptions are intentional: GPIO 0 is the
BOOT button, and GPIO 2 drives the blue LED that many ESP32 boards carry.
Do not hold the button while the board resets, or it starts in download
mode. Set `BUTTON_PIN` or `STATUS_LED_PIN` to `-1` if the board has no such
button or LED.

### Power connections

| From | To | Note |
|------|----|------|
| INMP441 VDD | 3V3 | never 5 V |
| INMP441 GND | GND | |
| INMP441 L/R | GND | selects the left slot; 3V3 (right slot) works too, never leave it open |
| IR receiver VCC | 3V3 | keeps its output at 3.3 V; see [IR receiver](#ir-receiver) |
| IR receiver GND | GND | |
| 74AHCT125 VCC (pin 14) | +5 V | 100 nF to GND close to the pin |
| 74AHCT125 GND (pin 7) and 1OE (pin 1) | GND | enables the first gate |
| Strip +5V | power supply +5 V | 1000 µF across +5V and GND at this point |
| Strip GND | power supply GND | also connected to the ESP32's GND |
| ESP32 5V (VIN) | power supply +5 V | only when the board is not powered over USB |

### Circuit

```
 Microphone                     ESP32 (classic)               IR receiver
 INMP441                                                      VS1838B / TSOP38238
  VDD  ───────────────────────  3V3  ───────────────────────  VCC
  GND  ───────────────────────  GND  ───────────────────────  GND
  L/R  ──── GND                 GPIO27 ─────────────────────  OUT
  SCK  ───────────────────────  GPIO26
  WS   ───────────────────────  GPIO25
  SD   ───────────────────────  GPIO33

 LED output

  ESP32 GPIO23 ─── 1A (pin 2)  74AHCT125  1Y (pin 3) ─── 330 Ω ─── DIN   WS2812B strip
                   1OE (pin 1) ─── GND
                   VCC (pin 14) ── +5 V     GND (pin 7) ── GND

  Power supply +5 V ──┬─────────────────────┬─────────────── +5V ┐
                      │                     │                    │
                   ESP32 5V              1000 µF                 │  WS2812B strip
                                            │                    │
  Power supply GND ───┬─────────────────────┴─────────────── GND ┘
                      │
                   ESP32 GND
```

Tie the inputs of the three unused gates of the 74AHCT125 to GND: the
A inputs on pins 5, 9 and 12 and the OE inputs on pins 4, 10 and 13. CMOS
inputs must never float.

## Notes on the components

### Microphone

The INMP441 delivers 24-bit samples over I2S and needs no analogue
circuitry. Power it from 3V3 only. Its L/R pin decides whether it answers
in the left or the right half of each I2S frame. The firmware listens to
both halves and uses whichever carries a signal, so either connection
works. The pin must not be left open, however.

Two microphones can share SCK, WS and SD, one with L/R to GND and the other
with L/R to 3V3. The firmware detects both, mixes them for the analysis and
shows them separately in the `center` and `edges` variants of the level
meters. The console command `mic` forces a slot (`mic left`, `mic right`,
`mic stereo`) or returns to automatic detection (`mic auto`).

The INMP441 is a bottom-port microphone: sound reaches it through a small
hole in the module's circuit board. Keep this hole open and facing the
room. Inside an enclosure, place it behind an opening of a few millimetres
and seal the gap around it with foam, so that the enclosure does not act as
a resonator. The microphone handles up to 120 dB SPL, so it may sit close
to a loudspeaker. Keep the I2S wires shorter than about 20 cm.

### LED strip

A WS2812B pixel running from 5 V needs at least 3.5 V (0.7 × VDD) to read
a logical one. The ESP32's 3.3 V output is therefore outside the
specification. It often works on the bench, but fails intermittently with
longer wires or a slightly higher supply voltage. The 74AHCT125 removes this
uncertainty. Its TTL-compatible inputs accept 3.3 V, and its outputs swing
to the full 5 V.

The 330 Ω resistor sits close to the strip's first pixel. It damps
reflections on the data line and protects the first pixel's input. The
capacitor across the strip's supply absorbs the current surges that occur
when many pixels switch on at once. Data flows in one direction only, so
connect to the end marked DIN, or follow the arrows printed on the strip.

WS2812B strips expect the colours in the order green, red, blue
(`LED_COLOR_ORDER GRB`). If red and green appear swapped, change this
setting to `RGB`.

### IR receiver

Power the receiver from 3V3. Its output then switches between 0 and 3.3 V,
which the ESP32 reads safely. Powered from 5 V, the output would reach 5 V,
and the ESP32's inputs do not tolerate that voltage. A 100 nF capacitor
across the receiver's supply pins, as close to the receiver as possible,
protects it from interference from the LED supply. The receiver datasheets
also suggest about 100 Ω in series with the supply.

The VS1838B and the TSOP38238 both have the pin order OUT, GND, VCC when
viewed from the front (the dome). Receiver modules differ, so follow the
markings printed on the module. The receiver must have a clear view of the
remote; the visible light of the strip does not normally disturb it.

### Button and status LED

The BOOT button on the board is wired to GPIO 0 and ground and needs no
further parts. An external button is connected between any free GPIO and
GND. Set `BUTTON_PIN` to that GPIO; the internal pull-up resistor is
enabled. For a button that connects the pin to 3V3 instead, set
`BUTTON_ACTIVE_LOW` to `0`.

The status LED flashes briefly with every received key. It stays on during
a calibration, blinks quickly while a remote is being taught, and blinks
slowly while the global settings layer is open.

## Power budget

Each WS2812B pixel draws up to about 60 mA at full white (20 mA per
colour), plus about 1 mA when dark. The board itself needs about 100 mA;
allow 250 mA for it to leave a margin.

| Strip | Worst case at full white | Suggested supply and `LED_POWER_LIMIT_MA` |
|-------|--------------------------|-------------------------------------------|
| 30 pixels | 1.8 A | 5 V, 2 A; 1300 |
| 60 pixels | 3.6 A | 5 V, 3 A; 2000 (the default) |
| 144 pixels | 8.6 A | 5 V, 6 A; 4500 |
| 300 pixels | 18 A | 5 V, 10 A; 7500, power fed in at several points |

The firmware estimates the current of every frame from the pixel values.
When a frame would exceed `LED_POWER_LIMIT_MA`, it dims that frame just
enough to stay within the limit. Most effects stay well below the limit
anyway, because they rarely light the whole strip in white; the stroboscope
at high brightness is the main exception. A good choice for the limit is
80 % of the supply's rating minus the 250 mA allowed for the board,
rounded down; this gives the values in the table.

The copper on a strip is thin, and its voltage drops along the length. The
far end then looks dimmer and yellowish. For strips longer than about
100 pixels, feed 5 V and GND at both ends. Very long strips need an
additional feed every one to two metres. Wires carrying 3 A or more should
have a cross-section of at least 0.75 mm² (AWG 18).

Never power the strip through the development board. Its USB connector and
its 5 V track are not designed for several amperes. When the board is
supplied from the external 5 V supply through its 5V pin, disconnect that
wire before you connect the board to a computer, unless you know that the
board has a diode protecting its USB port. Keep the ground connection in
place at all times.

Long strips also take longer to update: about 30 µs per pixel. A 60-pixel
frame takes 1.8 ms. Strips of more than about 300 pixels cannot be updated
100 times per second; for these, raise `FRAME_INTERVAL_MS`, for example to
`20` for 50 frames per second.

## Configuration

All build-time settings live in `src/Config.h`. Each can be overridden
without editing the file, for example in `platformio.ini`:

```ini
build_flags = ${env.build_flags} -D LED_COUNT=144 -D LED_POWER_LIMIT_MA=5000
```

| Setting | Default | Meaning |
|---------|---------|---------|
| `LED_COUNT` | 60 | number of pixels |
| `LED_PIN` | 23 (S3: 5) | strip data pin |
| `LED_COLOR_ORDER` | `GRB` | colour order of the strip |
| `LED_POWER_LIMIT_MA` | 2000 | current budget of the strip in mA; 0 disables the limit |
| `MIC_SCK_PIN`, `MIC_WS_PIN`, `MIC_SD_PIN` | 26, 25, 33 (S3: 12, 11, 10) | I2S pins |
| `IR_PIN` | 27 (S3: 13) | IR receiver output |
| `BUTTON_PIN` | 0 | push button; `-1` if there is none |
| `BUTTON_ACTIVE_LOW` | 1 | `1` if the button connects the pin to GND |
| `STATUS_LED_PIN` | 2 (S3: −1) | status LED; `-1` if there is none |
| `MIC_SAMPLE_RATE` | 22050 | microphone sample rate in Hz |
| `CALIBRATION_SECONDS` | 3 | duration of the noise measurement |
| `REMOTE_LAYOUT` | 0 | remote layout at first start: 0 = WAVGAT, 1 = KEYES |
| `FRAME_INTERVAL_MS` | 10 | time between two frames (10 ms = 100 frames per second) |

## First start

Bring the device up in stages, so that a fault can be traced to one part.

1. **Firmware only.** Connect the board over USB, with the strip's supply
   switched off. Flash the firmware (see the [README](../README.md)) and
   open the serial monitor at 115200 baud. After a reset the firmware
   prints its version, the state of the stored settings and the current
   effect. Type `help` to see the commands and `info` to check the
   configured pins.
2. **Microphone.** Type `audio`. The answer shows the input level in dBFS,
   the level of each I2S slot, the slot in use and the bus state. `bus ok`
   means samples arrive. `bus no data` means they do not; check SD, SCK, WS
   and the L/R pin. In a quiet room the level lies roughly between −85 and
   −65 dBFS. It should rise by 20 dB or more when you speak close to the
   microphone.
3. **Remote.** Type `ir monitor on` and press a few keys. Each key prints a
   line such as `ir: address 0x0000 command 0x45`. If nothing appears,
   check the receiver's wiring. If codes appear but the keys do nothing,
   see [REMOTE.md](REMOTE.md). Type `ir monitor off` when done.
4. **Strip.** Switch on the strip's supply and lower the brightness with
   `bright 1`. Select `effect 7` and then `set hue 0`: the strip should
   glow red. If it glows green, change `LED_COLOR_ORDER`. Raise the
   brightness step by step with `bright`.
5. **Calibration.** Make the room quiet and hold **0** on the remote for
   1.5 s (or type `calibrate`). The strip breathes blue for about three
   seconds and then pulses twice in green. Three orange pulses mean that
   the room was too loud; three red pulses mean that the microphone
   delivered no signal.

## Troubleshooting

| Symptom | Likely cause and remedy |
|---------|-------------------------|
| Strip stays dark | power switched off with **\***; strip supply missing; data connected to DOUT instead of DIN; no common ground |
| First pixels flicker or show random colours | missing level shifter or common ground; data wire too long; 330 Ω resistor missing |
| Red and green swapped | set `LED_COLOR_ORDER` to `RGB` |
| Far end of a long strip dim or yellowish | voltage drop; feed power at both ends |
| Board resets when the light is bright | power supply too small; lower `LED_POWER_LIMIT_MA` or use a larger supply |
| First pixel blinks red | the microphone delivers no data; check its wiring and supply, then type `audio` |
| Lights flicker in a quiet room | noise floor not calibrated; hold **0** for 1.5 s in silence |
| Effects react weakly | calibration made during music; repeat it in silence; raise **sens** (or **gain**) with the up key |
| Remote does nothing | see [REMOTE.md](REMOTE.md): check `ir monitor`, try `ir layout keyes`, or teach the remote |
