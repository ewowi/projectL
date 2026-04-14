# PreviewModule

> A consumer Module that reads the blended output from a ConsumerLayer each loop() and logs a checksum of the frame. Refactored in phase 4 — now reads from a ConsumerLayer instead of a specific SineEffectModule. A WebGL previewer is added in phase 6.

---

## What it does

On each `loop()` call, `PreviewModule` reads the latest blended `Channel*` from a `ConsumerLayer` (via the atomic `readyChannel()` pointer), computes a byte-sum checksum over all pixels, and logs it every N ticks. The varying checksum confirms that the producer pipeline is writing new frames and the blend is reaching the preview. The module knows nothing about specific effects — the ConsumerLayer is its only dependency.

---

## Controls

| Parameter | Type | Default | Description |
|---|---|---|---|
| `source` | constructor arg (wiring) | — | `ConsumerLayer*` to read from |
| `logEveryN` | constructor arg | 100 | Log a checksum line every this many ticks |

`source` is a data-flow input (wired before `setup()`). JSON schema controls (including a `zoom` slider for the WebGL previewer) are added in phase 6.

---

## Platform notes

Runs on PC and ESP32 without modification. The checksum loop over 16×16 pixels takes ~0.02 ms on ESP32 (~48 K fps) and is sub-microsecond on PC.

---

## Build and run results

See [build-and-runtime.md](build-and-runtime.md) for consolidated timings across all phases.

**Phase 3 summary — PC:** ~6.5 M fps own (sub-microsecond). **ESP32:** ~48.5 K fps own (0.021 ms avg). The checksum oscillates as the sine wave animates — confirming blended frames are reaching the preview. **Phase 4 summary — ESP32:** ~47.7 K fps (unchanged; ConsumerLayer, not PreviewModule, owns the blend cost).

---

## Source

- [src/modules/PreviewModule.h](../../src/modules/PreviewModule.h)
- [src/modules/layer/ConsumerLayer.h](../../src/modules/layer/ConsumerLayer.h)
- [tests/test_phase3.cpp](../../tests/test_phase3.cpp)
- [tests/test_phase4.cpp](../../tests/test_phase4.cpp)
