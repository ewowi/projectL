# Release 4 — Platform Reach

> **Theme:** Extend projectMM cleanly to new hardware targets while eliminating the last platform coupling from module code. Release 3 cleaned the architecture; Release 4 makes that clean architecture run correctly on three hardware families — classic ESP32, ESP32-S3, and ESP32-P4 — with no `#ifdef` leaking into module logic.

---

## Release Overview

### What went well in Release 3 — build on this

| Strength | Notes |
|----------|-------|
| Clean layer model | `EffectsLayer` / `DriverLayer` / `GridLayout` hierarchy is stable and well-tested |
| Driver-sized effects | `onChildrenReady()` + `onSizeChanged()` propagate layout changes automatically |
| Coord3D mapping | `requestMappings()` / serpentine / `index_to_coords` foundation in place |
| StatefulModule audit | Hotpath vs non-hotpath field classification done; `meta_` store introduced |
| Live system tests | `deploy/live_suite.py` validates end-to-end pipelines on real hardware without USB |

### What Release 4 addresses

| Problem | Proposed fix |
|---------|-------------|
| `#ifdef ARDUINO` scattered through `src/modules/` | `pal::` namespace in `src/pal/`; modules become platform-clean |
| ESP32-P4 not yet a build target | Add `[env:esp32p4]` to PlatformIO; CI job added |
| No GPIO / LED driver output | First concrete hardware output via `pal::gpio_write()` + LED driver module |
| PSRAM allocation inline in `EffectsLayer` / `DriverLayer` | `pal::psram_malloc()` replaces inline guards |

---

## Sprints

| Sprint | Goal |
|--------|------|
| [Sprint 1](#sprint-1) | PAL v1 + ESP32-P4: zero `#ifdef ARDUINO` in modules, `pal::` namespace, ESP32-P4 PlatformIO env |

---

## Sprint 1 — PAL v1 + ESP32-P4 {#sprint-1}

*(Moved from Release 3 Sprint 7. PAL v1 and ESP32-P4 are tightly coupled — every platform difference that was an inline `#ifdef` becomes a PAL function — so they are done together as the opening sprint of Release 4.)*

### Scope

**Goal:** eliminate all `#ifdef ARDUINO` from `src/modules/` behind a `pal::` namespace, and land ESP32-P4 as the third supported hardware target.

#### PAL v1 — `src/pal/`

Thin header-only namespace wrapping the four platform calls used in modules today:

| PAL function | ESP32 implementation | PC implementation |
|---|---|---|
| `pal::millis()` | `::millis()` | `std::chrono` |
| `pal::micros()` | `::micros()` | `std::chrono` |
| `pal::log(fmt, ...)` | `Serial.printf` | `printf` |
| `pal::gpio_write(pin, val)` | `digitalWrite` | no-op |

`Timing.h` and `MemoryStats.h` become PAL headers. All `#ifdef ARDUINO` in `src/modules/` replaced; guards in `src/pal/` only.

`pal::psram_malloc(size)` / `pal::psram_free(ptr)` replace the inline `#ifdef ARDUINO ... ps_malloc() ... #else malloc() #endif` blocks in `EffectsLayer` and `DriverLayer`.

#### ESP32-P4 platform

Add `[env:esp32p4]` to `platformio.ini`. Key differences from S3:

- Bootloader offset `0x2000` (already handled in `deploy/flashfs.py` via `flash_args.json`).
- No onboard WiFi — `NetworkModule` and its children show `"not available"` in the UI rather than crashing; PAL isolates the capability check.
- Larger RAM/Flash budgets — `pal::psram_malloc()` is the primary interface; no inline guards.

#### CI

Add `esp32p4` compile job to `.github/workflows/ci.yml` alongside the existing `esp32dev` and `esp32s3_n16r8` jobs.

### Definition of Done

| # | Item |
|---|---|
| 1 | Zero `#ifdef ARDUINO` in `src/modules/`; all guards in `src/pal/` |
| 2 | `pal::millis()`, `pal::micros()`, `pal::log()`, `pal::gpio_write()` implemented for ESP32 and PC |
| 3 | `pal::psram_malloc()` / `pal::psram_free()` replace inline PSRAM guards in `EffectsLayer` / `DriverLayer` |
| 4 | `[env:esp32p4]` compiles cleanly; CI job green |
| 5 | `NetworkModule` degrades gracefully on P4 (no crash, `"not available"` status) |
| 6 | All tests pass on PC; all three boards compile in CI |
