# Remote control

Spectrum-Modern is operated with a 17-key infrared remote: ten digits, four
arrows, **OK**, **\*** and **#**. Remotes of this kind are sold cheaply under
names such as WAVGAT, KEYES and HX1838, and almost all of them use the NEC
protocol. The firmware knows two common layouts and can learn any other NEC
remote. All functions are also available on the serial console, and the
most important ones on a single push button.

## Using the remote

### Effect layer

In normal operation the keys act on the current effect.

| Key | Press | Hold |
|-----|-------|------|
| **1** … **9** | select effect 1 … 9 (and switch the light on if it was off) | |
| **0** | select effect 10 (on release) | 1.5 s: measure the room noise (calibration) |
| **\*** | switch the light on or off; it fades over half a second | |
| **#** | next variant of the current effect | |
| **◀** **▶** | change the effect's first parameter | repeats after 0.3 s |
| **▲** **▼** | change the effect's second parameter | repeats after 0.3 s |
| **OK** | open the global layer | |

Key **0** acts when it is released, because only then is it clear whether it
was held for a calibration. While the light is off, only the digits and
**\*** have an effect; both switch it back on.

### Global layer

**OK** opens a second layer for the settings that apply to all effects. The
last pixel of the strip breathes white as long as this layer is open.

| Key | Action |
|-----|--------|
| **▲** **▼** | brightness, ten levels |
| **◀** **▶** | background glow, six levels (the lowest switches it off) |
| **OK** | return to the effect layer |

The layer also closes by itself after 10 s without a key press. Selecting
an effect with a digit returns to the effect layer at once.

### Effects and their parameters

Every effect remembers its own variant and parameters. Each press of an
arrow changes a parameter by one step. Most parameters run from 1 to 10;
the hue parameters wrap around, so the colour wheel can be travelled in
either direction.

| Key | Effect | Variants (**#**) | **◀** **▶** | **▲** **▼** |
|-----|--------|------------------|-------------|-------------|
| 1 | level meter | center, edges, single | smooth: how fast the bar falls | gain: how far the bar reaches |
| 2 | rainbow level meter | center, edges, single | smooth | speed of the colours |
| 3 | five stripes | classic, bands | smooth: how fast a lamp fades | sens: sensitivity |
| 4 | three stripes | flash, level | smooth | sens |
| 5 | colour flash | all, low, mid, high, mix | smooth | sens |
| 6 | stroboscope | steady, beat, beat-color | soft: rounded flashes | steady: rate, 1 to 10 Hz; beat variants: sens |
| 7 | ambient light | solid, fade, rainbow | solid: hue; fade: cycle time; rainbow: flow speed | solid and fade: saturation; rainbow: density |
| 8 | running lights | all, low, mid, high | speed | sens |
| 9 | spectrum analyser | center, linear | spread of the colours | hue of the first band |
| 0 | ripples | random, center | speed | sens |

A higher **sens** lets weaker accents trigger a flash; a higher **smooth**
makes the light fade more slowly. In the variants `center` and `edges` the
two halves of a level meter show the left and the right microphone when two
are fitted. With one microphone both halves move together.

### What the strip shows

The strip is the device's only display, so it answers every key press.

| Event | Display |
|-------|---------|
| effect selected | white dots at the start of the strip, one per effect number |
| variant selected | yellow dots, one per variant number |
| parameter changed | short bar at the start of the strip; blue for **◀** **▶**, orange for **▲** **▼** |
| brightness or glow changed | white bar (brightness) or purple bar (glow) |
| global layer open | last pixel breathes white |
| calibration running | whole strip breathes blue |
| calibration finished | two green pulses; three orange pulses: room too loud; three red pulses: no microphone signal |
| microphone fault | first pixel blinks red (sound-reactive effects only) |

The dots and bars disappear after one and a half seconds. Settings are
stored five seconds after the last change and survive a power cycle.

## Remote layouts

### Built-in code tables

Both built-in layouts use the NEC address `0x00`. They differ in the
command byte assigned to each key.

| Key | WAVGAT | KEYES | | Key | WAVGAT | KEYES |
|-----|--------|-------|-|-----|--------|-------|
| ▲ | `0x18` | `0x46` | | 5 | `0x40` | `0x18` |
| ▼ | `0x52` | `0x15` | | 6 | `0x43` | `0x5E` |
| ◀ | `0x08` | `0x44` | | 7 | `0x07` | `0x08` |
| ▶ | `0x5A` | `0x43` | | 8 | `0x15` | `0x1C` |
| OK | `0x1C` | `0x40` | | 9 | `0x09` | `0x5A` |
| 1 | `0x45` | `0x16` | | 0 | `0x19` | `0x52` |
| 2 | `0x46` | `0x19` | | \* | `0x16` | `0x42` |
| 3 | `0x47` | `0x0D` | | # | `0x0D` | `0x4A` |
| 4 | `0x44` | `0x0C` | | | | |

The WAVGAT layout is active after the first start. As a rule of thumb, it
matches remotes with the digits above the arrow keys, while the KEYES
layout matches remotes with the arrow keys at the top. Remotes sold under
the same name are not always identical, however, so check the codes as
described below.

### Checking a remote

Connect the board to a computer, open a serial monitor at 115200 baud and
type:

```
ir monitor on
```

Every key press now prints the decoded address and command, for example
`ir: address 0x0000 command 0x45`. Compare the commands with the table
above and choose the matching layout:

```
ir layout wavgat
ir layout keyes
```

If no line appears at all, the receiver does not see the remote: check its
wiring (see [HARDWARE.md](HARDWARE.md#ir-receiver)) and the remote's battery.
A remote that uses a protocol other than NEC, such as RC-5 or Sony SIRC,
prints nothing either. Such remotes are not supported. Type
`ir monitor off` when you are done.

### Teaching another remote

Any NEC remote with at least 17 keys can be taught, including remotes with
a different address or with extended 16-bit addresses.

1. Type `ir learn` on the serial console.
2. The first 17 pixels of the strip show the progress. The blinking white
   pixel marks the key that is expected next.
3. Press the keys in this order: **▲ ▼ ◀ ▶ OK 1 2 3 4 5 6 7 8 9 0 \* #**.
   Each accepted key turns its pixel aqua, and the console names the next
   key. Holding a key does not count twice.
4. A code that is already assigned to an earlier key makes the strip pulse
   red once and is ignored. Press the correct key instead.
5. After the seventeenth key the strip pulses green twice. The learned
   layout is now stored and active.

`ir cancel` stops learning without changing anything. `ir layout learned`
returns to a taught remote after switching to a built-in layout, and
`ir clear` forgets the learned codes (the WAVGAT layout then becomes active
if the learned one was in use).

## Without the remote

### Push button

The BOOT button of the board (or an external button, see
[HARDWARE.md](HARDWARE.md#button-and-status-led)) offers the basic
functions:

| Gesture | Action |
|---------|--------|
| click | next effect (switches the light on if it was off) |
| double click | light on or off |
| long press (0.9 s) | measure the room noise |

### Serial console

The console runs at 115200 baud and accepts one command per line. It covers
every function of the remote and adds diagnostics.

| Command | Action |
|---------|--------|
| `status` | current settings, including the parameters of the current effect and their keys |
| `effect <1-10\|name>` | select an effect, e.g. `effect 9` or `effect spectrum` |
| `variant <n\|name\|next>` | select a variant of the current effect |
| `set <param\|index> <value>` | set a parameter of the current effect, e.g. `set sens 8` |
| `bright <1-10>` | brightness level |
| `glow <0-5>` | background glow level |
| `power [on\|off\|toggle]` | switch the light on or off |
| `key <name> [hold-ms]` | simulate a remote key (`up down left right ok 0-9 star hash`) |
| `calibrate` | measure the room noise |
| `mic <auto\|left\|right\|stereo>` | microphone slot selection |
| `audio` | live audio levels, microphone state and processing load |
| `ir layout <wavgat\|keyes\|learned>` | choose the remote layout |
| `ir learn`, `ir cancel`, `ir clear` | teach, abort or forget another remote |
| `ir monitor <on\|off>` | print every received infrared code |
| `info` | firmware version, chip, memory, pins and frame rate |
| `save`, `factory`, `reboot` | save now, restore the factory settings, restart |

`factory` erases the stored settings, the learned remote and the noise
calibration.

## How the decoding works

A demodulating receiver pulls its output low while it sees the 38 kHz
carrier, so every pulse of the NEC protocol begins with a falling edge. The
firmware records only the times of these falling edges in an interrupt and
decodes them later in the main loop. The interval between two falling edges
is a pulse plus the following pause. The receiver's delay is the same on
both edges, so it cancels out.

| NEC element | Nominal interval | Accepted |
|-------------|------------------|----------|
| leader of a frame | 13.5 ms | 12.5 to 14.7 ms |
| repeat code | 11.25 ms | 10.2 to 12.3 ms |
| bit 0 | 1.125 ms | 0.725 to 1.525 ms |
| bit 1 | 2.25 ms | 1.75 to 2.75 ms |

A frame carries the address, its inverse, the command and its inverse. A
frame whose command check fails is discarded. If the address check fails,
the two address bytes are read as an extended 16-bit address. While a key
is held, the remote sends a short repeat code every 108 ms. A repeat
code counts only if it arrives within 160 ms of the previous frame or
repeat. The key counts as released 250 ms after the last repeat, which
tolerates the loss of a single repeat code.
