# Spectrum

Sound-reactive lighting for WS2812B LED strips, built on the ESP32.

| Folder | Contents |
|--------|----------|
| [`Spectrum-Modern`](Spectrum-Modern) | the current firmware: INMP441 microphone, frequency analysis, ten effects and a 17-key infrared remote; see its [README](Spectrum-Modern/README.md) |
| [`Spectrum`](Spectrum) | first prototype: line-level audio on the ADC (GPIO 34 and 35), with a level meter and a rainbow level meter |
| [`SpectrumBT`](SpectrumBT) | prototype that receives the audio over Bluetooth (A2DP) and shows the same two level meters |
| [`SampleTest`](SampleTest) | measures how fast the ESP32's ADC can sample |

New work happens in `Spectrum-Modern`. Its
[design and migration plan](Spectrum-Modern/docs/PLAN.md) explains how it
replaces the prototypes. The older sketches are kept for reference.
