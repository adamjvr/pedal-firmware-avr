# pedal-firmware-avr

A heavily commented, multi-file Arduino firmware template for **ATmega328P-based guitar pedals**.

The project uses Arduino IDE for approachable setup and contributor workflow, while timing-critical acquisition, SPI, Timer1, ADC and EEPROM paths use direct AVR facilities where that improves determinism or efficiency.

## Architecture

```text
                    ATmega328P

 pots / CV ---> ADC hardware scan ----+
 buttons -----------------------------+--> EventQueue
 MIDI UART ---------------------------+       |
                                               v
                                      PedalController
                                       /     |      \
                                      /      |       \
                                presets    bypass     DSP backend
                                  EEPROM               |
                                                       v
                                                   SPI / DSP
```

This is an **integrated controller architecture**: one MCU owns the human interface, MIDI, presets, bypass policy, and DSP-control traffic.

## Design goals

- deterministic fixed-memory behavior;
- no dynamic allocation or Arduino `String` in project code;
- bounded foreground work and no `delay()`-driven state machines;
- approximately 500 Hz refresh of six analog controls;
- safe boot toward bypass/mute;
- generic replaceable DSP backend;
- CRC/integrity-aware preset storage;
- code comments that explain timing, invariants, data flow, and extension points.

## Arduino IDE

Open `pedal-firmware-avr.ino` with the Arduino AVR Boards package installed and select an ATmega328P target such as an Arduino Uno/Nano-compatible 16 MHz board.

The direct-register timing in `Config.h` currently assumes **16 MHz** and intentionally refuses an unreviewed clock change.

## Adapting it to a pedal

Start with:

1. `Config.h` — board pin map, timing and queue sizes.
2. `ProductProfile.cpp` — logical-control to DSP mapping and optional initialization data.
3. `DspBackend.h` — generic DSP contract.
4. Replace `DspBackend_GenericSpi.*` if your DSP has its own control protocol.
5. `PedalController.cpp` — system policy, preset behavior and bypass rules.

## License

Mozilla Public License 2.0 (`MPL-2.0`). See `LICENSE`.
