# Architecture

## Integrated controller model

```text
ADC/Buttons/MIDI -> semantic EventQueue -> PedalController -> {DSP, presets, bypass}
```

Time-sensitive hardware acquisition is kept short and deterministic. Application policy remains in foreground code. The DSP backend is replaceable, so the same controller skeleton can drive different audio processors.

### Concurrency rule

Interrupt-owned data is treated as a publication boundary. Foreground code copies a coherent snapshot before filtering or policy work. No musical/product policy should be added to an ISR.

### Memory rule

The ATmega328P has little SRAM, so buffers are fixed, queues are bounded, and large DSP blocks are streamed rather than duplicated in RAM.

### Safety rule

Boot and fault behavior should prefer bypass/mute until controller and DSP state are known-good.
