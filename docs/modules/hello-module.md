# HelloModule

> A minimal Module that counts ticks and logs periodically. Used to verify the Module lifecycle, the Scheduler, and the hot-path timing harness. Not a production Module.

---

## What it does

`HelloModule` increments a counter on every `loop()` call and prints a log line every N ticks (default 100). On `teardown()` it resets the counter to zero, demonstrating the zero-residue invariant all Modules must satisfy.

---

## Controls

| Parameter | Type | Default | Description |
|---|---|---|---|
| `logEveryN` | constructor arg | 100 | Print a log line every this many ticks |

JSON schema controls are added in phase 4. HelloModule has no hot-path output and no runtime-configurable controls for now.

---

## Platform notes

Runs on PC and ESP32 without modification. Uses `printf`, which on ESP32 Arduino outputs to the USB serial port after `Serial.begin()`.

---

## Footprint (`esp32dev`, phase 2 baseline)

| | Used | Available |
|---|---|---|
| RAM | 13 764 bytes (4.2%) | 327 680 bytes |
| Flash | 144 241 bytes (11.0%) | 1 310 720 bytes |

Delta vs phase 1: +40 bytes RAM, +1 672 bytes Flash (Scheduler + HelloModule).

---

## Build and run results

See [build-and-runtime.md](build-and-runtime.md) for consolidated timings across all phases.

**Phase 2 summary — PC:** ~45 M fps (timing resolution limit; sub-microsecond true cost). **ESP32:** ~53 K fps reported, but inflated by UART back-pressure — true cost ~1–2 µs. See the UART saturation note in [build-and-runtime.md — Phase 2 ESP32](build-and-runtime.md#phase-2--hellomodule-only-1).

---

## Source

- [src/modules/HelloModule.h](../../src/modules/HelloModule.h)
- [src/core/Module.h](../../src/core/Module.h)
- [src/core/Scheduler.h](../../src/core/Scheduler.h)
- [tests/test_phase2.cpp](../../tests/test_phase2.cpp)
