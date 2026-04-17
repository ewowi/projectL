# PreviewModule

> A consumer Module that reads the blended output from a ConsumerLayer each loop() and logs a checksum of the frame. Refactored in [Release 1, Sprint 5](../development/release-01.md#sprint-5-layer-refactor) — now reads from a ConsumerLayer instead of a specific SineEffectModule. [Release 1, Sprint 7](../development/release-01.md#sprint-7-modulemanager-and-persistence) adds ModuleManager wiring and state persistence.

---

## What it does

On each `loop()` call, `PreviewModule` reads the latest blended `Channel*` from a `ConsumerLayer` (via the atomic `readyChannel()` pointer), computes a byte-sum checksum over all pixels, and logs it every N ticks. The varying checksum confirms that the producer pipeline is writing new frames and the blend is reaching the preview. The module knows nothing about specific effects — the ConsumerLayer is its only dependency.

---

## Controls

| Parameter | Source | Default | Description |
|---|---|---|---|
| `source` | `setInput("source", ...)` | — | `ConsumerLayer*` to read from |
| `logEveryN` | `setProps` / `loadState` | 100 | Log a checksum line every this many ticks |

`source` is a data-flow input — wired by the ModuleManager before `setup()` via the `"inputs"` field in `state/modulemanager.json`. `logEveryN` is a persisted control: set by `setProps()` and/or `loadState()`, saved by `saveState()` to `state/<id>.json`.

---

## Platform notes

Runs on PC and ESP32 without modification. The checksum loop over 16×16 pixels takes ~0.02 ms on ESP32 (~48 K fps) and is sub-microsecond on PC.

---

## Build and run results

See [Release 1 — Proof of Concept](../development/release-01.md) for consolidated timings across all sprints.

**Sprint 4 summary — PC:** ~6.5 M fps own (sub-microsecond). **ESP32:** ~48.5 K fps own (0.021 ms avg). The checksum oscillates as the sine wave animates — confirming blended frames are reaching the preview. **Sprint 5 summary — ESP32:** ~47.7 K fps (unchanged; ConsumerLayer, not PreviewModule, owns the blend cost).

---

## Source

- [src/modules/PreviewModule.h](https://github.com/ewowi/projectMM/blob/main/src/modules/PreviewModule.h)
- [src/modules/layer/ConsumerLayer.h](https://github.com/ewowi/projectMM/blob/main/src/modules/layer/ConsumerLayer.h)
- [tests/test_sine_effect.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_sine_effect.cpp)
- [tests/test_layers.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_layers.cpp)
- [tests/test_module_manager.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_module_manager.cpp)
