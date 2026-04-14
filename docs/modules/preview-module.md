# PreviewModule

> A consumer Module that reads the blended output from a ConsumerLayer each loop() and logs a checksum of the frame. Refactored in phase 4 — now reads from a ConsumerLayer instead of a specific SineEffectModule. Phase 7 adds ModuleManager wiring and state persistence.

---

## What it does

On each `loop()` call, `PreviewModule` reads the latest blended `Channel*` from a `ConsumerLayer` (via the atomic `readyChannel()` pointer), computes a byte-sum checksum over all pixels, and logs it every N ticks. The varying checksum confirms that the producer pipeline is writing new frames and the blend is reaching the preview. The module knows nothing about specific effects — the ConsumerLayer is its only dependency.

---

## Controls

| Parameter | Source | Default | Description |
|---|---|---|---|
| `source` | `setInput("source", ...)` | — | `ConsumerLayer*` to read from |
| `logEveryN` | `setProps` / `loadState` | 100 | Log a checksum line every this many ticks |

`source` is a data-flow input — wired by the ModuleManager before `setup()` via the `"inputs"` entry in `modules.json`. `logEveryN` is a persisted control: set by `setProps()` and/or `loadState()`, saved by `saveState()` to `state/<id>.json`.

---

## Platform notes

Runs on PC and ESP32 without modification. The checksum loop over 16×16 pixels takes ~0.02 ms on ESP32 (~48 K fps) and is sub-microsecond on PC.

---

## Build and run results

See [build-and-runtime.md](build-and-runtime.md) for consolidated timings across all phases.

**Phase 3 summary — PC:** ~6.5 M fps own (sub-microsecond). **ESP32:** ~48.5 K fps own (0.021 ms avg). The checksum oscillates as the sine wave animates — confirming blended frames are reaching the preview. **Phase 4 summary — ESP32:** ~47.7 K fps (unchanged; ConsumerLayer, not PreviewModule, owns the blend cost).

---

## Source

- [src/modules/PreviewModule.h](https://github.com/ewowi/projectMM/blob/main/src/modules/PreviewModule.h)
- [src/modules/layer/ConsumerLayer.h](https://github.com/ewowi/projectMM/blob/main/src/modules/layer/ConsumerLayer.h)
- [tests/test_phase3.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_phase3.cpp)
- [tests/test_phase4.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_phase4.cpp)
- [tests/test_phase7.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_phase7.cpp)
