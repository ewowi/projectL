# PreviewModule

> A consumer Module that reads from a producer's ready channel each loop() and logs a checksum of the frame. No UI in phase 3 — the checksum confirms the consumer sees the buffer the producer wrote. A WebGL previewer is added in phase 4.

---

## What it does

On each `loop()` call, `PreviewModule` reads the latest `Channel*` from a `SineEffectModule` (via the atomic `readyChannel()` pointer), computes a byte-sum checksum over all pixels, and logs it every N ticks. The varying checksum value confirms that the producer is writing new frames and the consumer is reading them.

---

## Controls

| Parameter | Type | Default | Description |
|---|---|---|---|
| `source` | constructor arg | — | Pointer to the `SineEffectModule` to read from |
| `logEveryN` | constructor arg | 100 | Log a checksum line every this many ticks |

JSON schema controls (including a `zoom` slider for the WebGL previewer) are added in phase 4.

---

## Platform notes

Runs on PC and ESP32 without modification. The checksum loop over 16×16 pixels takes ~0.02 ms on ESP32 (~48 K fps) and is sub-microsecond on PC.

---

## Build and run results (phase 3)

### PC

```
PreviewModule                 1000    0.0002    0.0000    0.0010  6451613.0
[PreviewModule] tick 100 checksum 98844
[PreviewModule] tick 200 checksum 98166
...
```

### ESP32

```
PreviewModule                 1000    0.0206    0.0190    0.0690   48555.5
[PreviewModule] tick 100 checksum 98844
[PreviewModule] tick 200 checksum 98166
...
```

The checksum oscillates as the sine wave animates — confirming producer frames are reaching the consumer. Full logs: [build-logs/run-pc.log](../../build-logs/run-pc.log), [build-logs/run-esp32.log](../../build-logs/run-esp32.log).

---

## Source

- [src/modules/PreviewModule.h](../../src/modules/PreviewModule.h)
- [src/modules/SineEffectModule.h](../../src/modules/SineEffectModule.h)
- [tests/test_phase3.cpp](../../tests/test_phase3.cpp)
