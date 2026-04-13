# SineEffectModule

> A 2D sine-wave effect producer. Writes greyscale RGB values into a double-buffered channels array each loop(). Used as the first production-style Module and as the producer half of the phase 3 walking skeleton.

---

## What it does

On each `loop()` call, `SineEffectModule` fills a 2D pixel grid with a greyscale sine pattern:

```
v = amplitude × sin(frequency × (x + y + tick))
pixel = RGB{ v→[0,255], same, same }
```

`tick` increments every loop, so the pattern animates smoothly. The completed frame is published atomically via a `Channel*` pointer so a consumer running on a separate thread or core can read it without a lock (double-buffer pattern).

---

## Controls

| Parameter | Type | Default | Description |
|---|---|---|---|
| `width` | constructor arg | — | Grid width in pixels |
| `height` | constructor arg | — | Grid height in pixels |
| `frequency` | constructor arg | 1.0 | Spatial + temporal frequency of the sine wave |
| `amplitude` | constructor arg | 1.0 | Amplitude (1.0 = full range 0–255) |

JSON schema controls are added in phase 4.

---

## Consumer interface

```cpp
Channel* readyChannel() const;  // atomic read — safe to call from any thread
```

Returns a pointer to the latest completed frame, or `nullptr` before the first `loop()`.

---

## Platform notes

Uses `sinf()` and `new`/`delete`. On ESP32, `sinf` uses the hardware FPU but the 16×16 grid still takes ~3.9 ms/frame (~257 fps). On PC the same grid takes ~0.005 ms/frame (~203 K fps) — Clang vectorises the inner loop automatically.

---

## Footprint delta (phase 3, `esp32dev`, 16×16)

| | Phase 2 | Phase 3 | Delta |
|---|---|---|---|
| RAM | 13 764 B (4.2%) | 13 828 B (4.2%) | +64 B |
| Flash | 144 241 B (11.0%) | 149 025 B (11.4%) | +4 784 B |

The heap allocation for the two pixel buffers (2 × 16 × 16 × 3 = 1 536 bytes) is not reflected in the static RAM figure — it is drawn from the heap at `setup()` and freed at `teardown()`.

---

## Build and run results (phase 3)

### PC

```
SineEffectModule              1000    0.0049    0.0040    0.0350  203045.7
```

### ESP32

```
SineEffectModule              1000    3.1610    0.3220    3.9300     316.4
```

Full logs: [build-logs/build-esp32.log](../../build-logs/build-esp32.log), [build-logs/run-esp32.log](../../build-logs/run-esp32.log), [build-logs/run-pc.log](../../build-logs/run-pc.log).

---

## Source

- [src/modules/SineEffectModule.h](../../src/modules/SineEffectModule.h)
- [src/core/Channel.h](../../src/core/Channel.h)
- [src/core/RGB.h](../../src/core/RGB.h)
- [tests/test_phase3.cpp](../../tests/test_phase3.cpp)
