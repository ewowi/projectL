# SineEffectModule

> A 2D sine-wave effect producer. Writes greyscale RGB values into a ProducerLayer each loop(). Introduced in [Release 1, Sprint 4](../development/release-01.md#sprint-4-pixel-pipeline); refactored in [Release 1, Sprint 5](../development/release-01.md#sprint-5-layer-refactor) to write through a Layer instead of owning its own buffers. [Release 1, Sprint 7](../development/release-01.md#sprint-7-modulemanager-and-persistence) adds ModuleManager wiring and state persistence.

---

## What it does

On each `loop()` call, `SineEffectModule` fills a 2D pixel grid with a greyscale sine pattern:

```
v = amplitude × sin(frequency × (x + y + tick))
pixel = RGB{ v→[0,255], same, same }
```

`tick` increments every loop, so the pattern animates smoothly. The module writes directly into the `ProducerLayer` it was wired to — it calls `acquireWriteBuffer()`, fills the pixels, then calls `publish()`. The ProducerLayer owns the double buffer and the atomic hand-off; `SineEffectModule` owns no pixel memory.

---

## Controls

| Parameter | Source | Default | Description |
|---|---|---|---|
| `layer` | `setInput("layer", ...)` | — | `ProducerLayer*` to write into; width/height come from the layer |
| `frequency` | `setProps` / `loadState` | 1.0 | Spatial + temporal frequency of the sine wave |
| `amplitude` | `setProps` / `loadState` | 1.0 | Amplitude (1.0 = full range 0–255) |

`layer` is a data-flow input — wired by the ModuleManager before `setup()` via the `"inputs"` field in `state/modulemanager.json`. `frequency` and `amplitude` are controls set by `setProps()` (from the `"props"` field in `state/modulemanager.json`) and/or `loadState()` (from `state/sine1.json`). `loadState` wins over `setProps` when a persisted value exists.

Both are persisted: `saveState()` writes `{"frequency": ..., "amplitude": ...}` to `state/<id>.json`.

---

## Platform notes

Uses `sinf()`. The module owns no pixel memory — allocation is in `ProducerLayer`. On ESP32, `sinf` uses the hardware FPU; a 16×16 grid takes ~3.9 ms/frame (~316 fps including layer write). On PC the same grid takes ~0.0014 ms/frame (~714 K fps) — Clang vectorises the inner loop automatically.

---

## Footprint delta (Sprint 4, `esp32dev`, 16×16)

| | Sprint 3 | Sprint 4 | Delta |
|---|---|---|---|
| RAM | 13 764 B (4.2%) | 13 828 B (4.2%) | +64 B |
| Flash | 144 241 B (11.0%) | 149 025 B (11.4%) | +4 784 B |

The heap allocation for the two pixel buffers (2 × 16 × 16 × 3 = 1 536 bytes) is not reflected in the static RAM figure — it is drawn from the heap at `setup()` and freed at `teardown()`.

---

## Build and run results

See [build-and-run-01.md](../development/build-and-run-01.md) for consolidated timings across all phases.

**Sprint 4 summary — PC:** ~203 K fps own (0.005 ms avg). **ESP32:** ~316 fps own (3.16 ms avg, 0.32–3.93 ms spread). **Sprint 5 summary — PC:** ~734 K fps own (0.0014 ms avg). **ESP32:** ~251 fps own (3.98 ms avg).

---

## Source

- [src/modules/SineEffectModule.h](https://github.com/ewowi/projectMM/blob/main/src/modules/SineEffectModule.h)
- [src/modules/layer/ProducerLayer.h](https://github.com/ewowi/projectMM/blob/main/src/modules/layer/ProducerLayer.h)
- [src/modules/layer/Channel.h](https://github.com/ewowi/projectMM/blob/main/src/modules/layer/Channel.h)
- [src/modules/layer/RGB.h](https://github.com/ewowi/projectMM/blob/main/src/modules/layer/RGB.h)
- [tests/test_sine_effect.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_sine_effect.cpp)
- [tests/test_layers.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_layers.cpp)
- [tests/test_module_manager.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_module_manager.cpp)
