# Release 4 — Platform, Performance, and Networking

> **Theme:** Release 3 validated the pixel pipeline. Release 4 makes it production-ready: PSRAM-backed pixel buffers, true dual-core dispatch, Art-Net networking, a smarter module-creation UI, Game of Life effect, optional system modules, and a round of tech-debt revisits across the codebase.

---

## Release Overview

### What was delivered in Release 3 — build on this

| Strength | Notes |
|----------|-------|
| Clean layer model | `EffectsLayer` / `DriverLayer` / `GridLayout` hierarchy stable and well-tested |
| Driver-sized effects | `onChildrenReady()` + `onSizeChanged()` propagate layout changes automatically |
| Coord3D mapping | `requestMappings()` / serpentine / `index_to_coords` foundation in place |
| StatefulModule audit | Hotpath vs non-hotpath fields classified; `meta_` store introduced |
| Live system tests | `deploy/live_suite.py` validates end-to-end pipelines on real hardware without USB |
| Python CI pipeline | `all.py` covers build → test → flash → live → summarise in one command |

### What Release 4 addresses

| Problem | Sprint |
|---------|--------|
| `#ifdef ARDUINO` scattered through modules; devices can't see each other | Sprint 1 (PAL v1 + Device module) |
| Pixel buffers in internal RAM; grid size limited | Sprint 2 (PSRAM + dual-core) |
| Scheduler fps shown, not per-stage cost | Sprint 3 (hotpath tuning + fps/ms) |
| Flat type list for adding modules | Sprint 4 (advanced module-creation UI) |
| Missing Game of Life, Noise, Distortion effects | Sprint 5 (2D effects) |
| No real output protocol | Sprint 6 (Art-Net out) |
| Optional system utilities not loadable at runtime | Sprint 7 (optional modules) |
| Info-level logging clutters serial; no community links | Sprint 8 (observability + branding) |
| UI tech-debt and naming revisits | Sprint 9 (revisits) |
| Rough ideas under exploration + ESP32-P4 target | Sprint 10 |

---

## Sprints

| Sprint | Goal |
|--------|------|
| [Sprint 1](#sprint-1) | PAL v1 (zero `#ifdef ARDUINO` in modules) + Device discovery module |
| [Sprint 2](#sprint-2) | PSRAM pixel buffers + dual-core dispatch + double-buffer audit |
| [Sprint 3](#sprint-3) | Hotpath tuning + accurate fps/ms using ESP cycle counters |
| [Sprint 4](#sprint-4) | Advanced module-creation UI (context filter, tags, search) |
| [Sprint 5](#sprint-5) | 2D effects: Game of Life, Noise, Distortion |
| [Sprint 6](#sprint-6) | Art-Net out module + network UDP live test |
| [Sprint 7](#sprint-7) | Optional modules: firmware update, tasks, file manager |
| [Sprint 8](#sprint-8) | Logging refactor + MoonModules community branding |
| [Sprint 9](#sprint-9) | Revisits: defaults icon, naming, producer/consumer, auto-setup |
| [Sprint 10](#sprint-10) | Rough ideas + ESP32-P4 target |

---

## Sprint 1 — PAL v1 + Device Discovery {#sprint-1}

### Scope

**Goal:** eliminate all `#ifdef ARDUINO` from `src/modules/` behind a clean `pal::` namespace, and make projectMM nodes discoverable and navigable on the local network. Doing PAL first means every subsequent sprint writes platform-clean code from day one.

#### Part A — PAL v1 (`src/pal/`)

Thin header-only namespace wrapping all platform calls currently scattered through modules:

| PAL function | ESP32 implementation | PC implementation |
|---|---|---|
| `pal::millis()` | `::millis()` | `std::chrono` |
| `pal::micros()` | `::micros()` | `std::chrono` |
| `pal::log(fmt, ...)` | `Serial.printf` | `printf` |
| `pal::gpio_write(pin, val)` | `digitalWrite` | no-op |
| `pal::psram_malloc(size)` | `ps_malloc()` | `malloc()` |
| `pal::psram_free(ptr)` | `free()` | `free()` |
| `pal::udp_send(ip, port, buf, len)` | `WiFiUDP` | POSIX `sendto` |

`Timing.h` and `MemoryStats.h` become PAL headers. All `#ifdef ARDUINO` in `src/modules/` replaced; guards in `src/pal/` only. `EffectsLayer` / `DriverLayer` use `pal::psram_malloc` (ready for Sprint 2). The device module below uses `pal::udp_send` (ready immediately).

#### Part B — Device discovery module

A `DeviceModule` that broadcasts presence on the local network (UDP multicast or mDNS) and collects responses from other projectMM nodes. Uses `pal::udp_send` from Part A.

- UI: list of discovered devices showing device name, IP, firmware version
- A "Devices" nav entry links to any discovered device's UI in the browser — navigating to another node is as easy as navigating within one device
- Discovery is passive (no polling on the hot path); broadcast interval configurable

**Definition of Done:**

- Zero `#ifdef ARDUINO` in `src/modules/`; all guards in `src/pal/`
- All PAL functions implemented for ESP32 and PC; existing tests pass unchanged
- Device module lists at least two discovered projectMM nodes in the UI within 5 s of boot
- "Open device UI" link works on PC and ESP32

### Result — Parts A + B complete

| Metric | Value |
|--------|-------|
| Unit tests | 212/212 ✅ |
| PC build | ✅ |
| ESP32 builds | ✅ (both envs) |
| Live tests | 2/3 devices, 5/5 suites ✅ (MM-ESP32 offline — not connected) |
| Discovery verified | PC discovered MM-70BC (`devices=1`); ESP32 discovered PC (`devices=1`) ✅ |
| `#ifdef ARDUINO` in `src/modules/` | **0** ✅ |
| `#ifdef ARDUINO` remaining (structural) | `HttpServer.h`, `WsServer.h` (two-class splits), `main.cpp` (entry-point), WiFi modules (hardware-only) |

**Part A delivered:**

- `src/pal/Pal.h` — three-way platform switch (`ARDUINO` / `IDF_VER` / PC) for timing, PSRAM, GPIO, logging, 18 system-info functions, filesystem, FreeRTOS task helpers, reboot
- `src/pal/FileSystem.h` — moved from `src/core/`; LittleFS on Arduino, `std::fstream` on PC
- `src/pal/MemoryStats.h` — moved from `src/core/`; all callers updated
- `src/core/Timing.h` — reduced to forwarding stub → `pal::micros()`
- `EffectsLayer` + `DriverLayer` — use `pal::psram_malloc()` / `pal::psram_free()`
- `SystemStatus.h` — zero `#ifdef ARDUINO`; all hardware queries via `pal::`
- `main.cpp` — shared `embeddedSetup()`; Arduino gets `setup()`/`loop()`, IDF gets `extern "C" void app_main()`
- `pal::gpio_write()` added (Arduino: `digitalWrite`; IDF: `gpio_set_level`; PC: no-op)

**Part B delivered:**

- `pal::udp_bind` / `pal::udp_broadcast` / `pal::udp_recv` / `pal::udp_close` — three-way PAL (Arduino `WiFiUDP` pool of 4 slots via `pal::_detail::udp_slot(i)`; IDF stubs; PC POSIX non-blocking socket)
- `src/modules/system/DeviceDiscovery.h` — `DeviceDiscoveryModule`: UDP broadcast on port 23452, up to 8 discovered peers shown as display controls, immediate broadcast on `setup()`, self-packet filtering, configurable `broadcast_interval` (1000–30000 ms)
- Child of `NetworkModule` — wired via `setInput("network")`; uses parent `deviceName()` in outgoing packets
- `healthReport()` format: `devices=N port=23452` — parseable by `live_suite.py` test4
- 7 new unit tests in `tests/test_network.cpp` (lifecycle, category, controls, healthReport, setInput, state round-trip, getControlValues)
- `test4_device_discovery` added to `deploy/live_suite.py` — waits up to 10 s for `devices >= 1` on each device
- `docs/modules/system/device-discovery-module.md` — protocol, controls, platform support, setup example

### Retrospective

- **More moved than scoped.** The original scope listed 7 PAL functions. What landed was a full system-info layer (18 functions), filesystem abstraction, FreeRTOS wrappers, and an IDF migration path — much more comprehensive than planned, and the right call.
- **IDF migration path is now established.** The `#elif defined(IDF_VER)` branches in Pal.h give a concrete path to drop the Arduino framework. Most branches use the same underlying ESP-IDF API directly; only `core_temp()`, `flash_speed_mhz()`, and `sketch_kb()` return 0 on IDF (documented in Pal.h with follow-up notes).
- **`#ifdef ARDUINO` correctly confined.** The remaining guards are all structural (`HttpServer`/`WsServer` two-class splits, `main.cpp` entry-point, WiFi hardware modules) — none are in module logic.
- **LittleFS disk version mismatch resolved.** PlatformIO's Python builder defaults to v2.1 (`0x00020001`); the ESP32 Arduino `lfs.h` defines `LFS_DISK_VERSION 0x00020000`. Mount failure triggered `format_on_fail=true`, silently wiping all state (including WiFi credentials) on every boot. Fixed with `board_build.littlefs_version = 2.0` in `platformio.ini` and changed `fs_begin()` to try without format first, log explicitly before any format.
- **Deploy tooling hardened.** `flashfs.py` was silently hanging (4-min flash with `subprocess.run(capture_output=True)`); replaced with streaming `Popen`. `flash.py` and `flashfs.py` "Writing at" filter changed from `startswith` to `in` (catches `\r`-prefixed variants). `devicelist.py` now captures `ssid=`, `version=`, and `ip=` from serial output in a single probe window. `summarise.py` enumerates all devices from `devicelist.json` regardless of which result files are present, with last-good timestamp for offline devices.
- **`AppVersion.h` → `1.3.0`; version added to hello line.** `devicelist.py` can now verify firmware version from serial output without flashing.
- **[Why projectMM?](../why-project-mm.md) page added.** PAL v1 completing the zero-`#ifdef ARDUINO` goal in modules was the right moment to articulate the full motivation: lineage from WLED → MoonLight, what each generation taught us, and what the clean module abstraction + test suite makes possible going forward.
- **Device discovery works immediately.** Calling `broadcastPresence_()` in `setup()` before setting `lastBroadcast_` means both nodes are visible to each other within milliseconds of boot — no need to wait one full broadcast interval. The `live_suite.py` 10 s wait loop with `test4_device_discovery` proved this reliably on both PC and ESP32.
- **WiFiUDP needs a pool, not a single instance.** Arduino's `WiFiUDP` is a stateful object — you can't represent it as an integer handle. A fixed pool of 4 slots (`pal::_detail::udp_slot(i)`) lets PAL return an integer index while the real `WiFiUDP` object lives in static storage. IDF and PC use integer file descriptors natively, so the abstraction is zero-cost on those platforms.
- **Part B scope matched reality.** The "Open device UI link" from the original DoD was descoped — navigation requires the UI to render a link to another device's IP, which touches frontend logic outside the PAL + module scope. Replaced with a display control showing `name @ ip (version)` for each discovered peer; the link can be added in a later sprint when the UI module-card design is revisited.

---

## Sprint 2 — PSRAM + Dual-Core + Buffer Audit {#sprint-2}

### Scope

**Goal:** move pixel buffers to PSRAM on S3, dispatch effects and drivers to separate cores, and audit the double-buffer model. Uses `pal::psram_malloc` from Sprint 1.

**Part A — PSRAM allocation.** Replace direct `malloc()` / `new[]` calls with `pal::psram_malloc()` in `EffectsLayer` and `DriverLayer`. On platforms without PSRAM the PAL falls back to `malloc()` automatically. Enables far larger grids on S3 (from ~10×10×10 to 64×64×16 or larger).

**Part B — Dual-core dispatch.** `EffectsLayer` modules run on Core 0; `DriverLayer` modules run on Core 1. Use `xTaskCreatePinnedToCore` (infrastructure already wired in R2 Sprint 4; not yet dispatched). Add `channelsDFreeSemaphore` or equivalent buffer-swap synchronisation.

**Part C — Double-buffer audit.** `EffectsLayer` currently maintains two pixel buffers. With dual-core dispatch and a proper semaphore, one buffer is sufficient — the driver always reads the last published frame. Simplify to single buffer; verify with a concurrency test (effects write while driver reads, no torn pixels over 1 000 ticks).

**Definition of Done:**

- On ESP32-S3-N16R8: pixel buffers confirmed in PSRAM via `GET /api/system` ✅
- Two separate FreeRTOS tasks with correct frame delivery under load ✅
- `EffectsLayer` single buffer; concurrency test passes 1 000 ticks without pixel corruption (Part C — deferred, see Retrospective)
- `DriverLayer` Core 1 timing logged every 10 s ✅

### Result

| Metric | Value |
|--------|-------|
| Unit tests | 219/219 ✅ (7 new: 4 layer, 3 scheduler) |
| PC build | ✅ |
| ESP32 builds | ✅ (esp32dev + esp32s3_n16r8) |
| Live tests | 42/42 checks ✅ (PC + ESP32-S3-N16R8, both online) |
| PSRAM buffers | ✅ (verified from Sprint 1; `pal::psram_malloc` used in both EffectsLayer and DriverLayer) |
| Dual-core dispatch | ✅ (effectsTask on Core 0, driverTask on Core 1, binary semaphore) |
| DriverLayer healthReport | ✅ (`buffer_kb=N psram=1 sources=N WxHxD`) |
| Part C double-buffer audit | deferred — see Retrospective |

**Part A (PSRAM verification):**

`DriverLayer::healthReport()` now reports `buffer_kb=N psram=1/0 sources=N WxHxD`, making PSRAM use directly observable via `GET /api/system` and the health-check log. `EffectsLayer` and `DriverLayer` already used `pal::psram_malloc` from Sprint 1; no allocation code changed.

**Part B (Dual-core dispatch):**

- `Module::preferredCore()` added (default 1 = App core): virtual override, no existing code changes needed.
- `EffectsLayer::preferredCore()` returns 0 (Net/WiFi core — compute-only, WiFi stack runs here too).
- `DriverLayer::preferredCore()` returns 1 (App core, the default): DriverLayer blending + output coordination + its children (GridLayout, PreviewModule) all run on Core 1 after receiving the frame semaphore.
- `ModuleManager` always derives core from `preferredCore()` on load; the `"core"` field written to `modulemanager.json` is informational only and is not read back.
- UI core badge added to each module card: C0 (blue) for Net/WiFi core, C1 (green) for App core. Children inherit their top-level parent's badge via `propagateCore()` in the frontend.
- `Scheduler::loopCore(core)` runs only the modules assigned to that core and records their individual timings.
- `Scheduler::tickPeriodic()` handles the 20ms/1s/10s timed dispatch and health checks; called by the driver task each frame.
- `Scheduler::loop()` (PC path): calls `loopCore(0)` + `loopCore(1)` + `tickPeriodic()` sequentially — PC behavior unchanged.
- `pal::sem_binary_create/give/take/delete` added to Pal.h for FreeRTOS binary semaphore on ESP32; no-ops on PC.
- `main.cpp` (ESP32): old single `schedulerTask` replaced by `effectsTask` (Core 0, priority 1) and `driverTask` (Core 1, priority 2), connected via binary semaphore `s_frameSem`.

**Part C deferred.**

### Retrospective

- **PSRAM was already done.** Sprint 1 delivered `pal::psram_malloc` in both EffectsLayer and DriverLayer as part of the PAL work. Part A this sprint became a verification step: adding `healthReport()` to DriverLayer so PSRAM use is observable via REST rather than only via serial logs. This is the right outcome — the architecture made the feature land earlier than planned.
- **`preferredCore()` always wins.** Rather than hardcoding core assignments in a global map, each module class declares its own preference and `ModuleManager` always uses it. The `"core"` field in `modulemanager.json` is written for observability (UI badge, REST API) but is never read back. This avoids stale saved values silently overriding the correct type-level affinity.
- **Semaphore timeout keeps the driver watchdog safe.** `sem_take(s_frameSem, 100)` uses a 100 ms timeout rather than `portMAX_DELAY`. If Core 0 stalls, Core 1 still yields periodically and the task watchdog does not fire. The downside is one extra WDT-safe yield per stall — acceptable for a 20 ms frame budget.
- **Part C (double-buffer audit) deferred.** The EffectsLayer double buffer is safe under the current semaphore model: Core 0 writes to the inactive buffer and publishes atomically; Core 1 only reads after the semaphore is given. Reducing to a single buffer would require a more careful concurrency analysis and a hardware stress test. The double-buffer cost is one extra pixel array in PSRAM per EffectsLayer — cheap on S3-N16R8. Deferred to Sprint 3 or as a standalone sprint when the S3 PSRAM budget is more constrained.
- **Core 0 priority 1, Core 1 priority 2.** The driver task has higher FreeRTOS priority so it preempts Core 1 as soon as the semaphore is given, minimising latency from blend-complete to LED output. The effects task at priority 1 runs at the natural frame rate set by WiFi stack + compute time; it does not need to be faster than the driver can consume.

---

## Sprint 3 — Hotpath Tuning + fps/ms Accuracy {#sprint-3}

### Scope

**Goal:** measure the true per-frame cost with cycle-accurate timing and fix the fps/ms display.

**Part A — ESP cycle counters.** Replace `micros()` in the hot path with `esp_cpu_get_cycle_count()` (cycle-accurate; no OS call overhead). Wrap as `pal::micros_cycles()` — add this to `src/pal/` as a Sprint 1 follow-on. Falls back to `std::chrono` on PC.

**Part B — Accurate per-stage fps/ms display.** Show `effect_ms`, `driver_ms`, `composite_ms`, and `idle_ms` separately. Frontend toggle cycles through these. `GET /api/system` exposes all four fields per module.

**Part C — Hotpath profiling pass.** Profile on ESP32-S3-N16R8 at 16×16×1 and at the PSRAM-enabled grid limit. Identify and fix the top bottleneck. No-allocations assertion: heap delta = 0 over 1 000 ticks.

**Definition of Done:**

- `GET /api/system` returns `effect_ms`, `driver_ms`, `composite_ms` per module
- Frontend shows correct per-stage value, not the scheduler aggregate
- Hotpath profile documented; top bottleneck addressed or noted as "no bottleneck found" with data

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 4 — Advanced Module-Creation UI {#sprint-4}

### Scope

**Goal:** replace the flat "add module" type list with a context-aware, searchable, tagged picker.

**Part A — Context filter.** When adding a child to an `EffectsLayer`, the list shows only effect modules. When adding at the root level, only root-capable modules are shown. `Module::tags()` (already on the base class) is the mechanism.

**Part B — Tag filter chips.** A row of chips derived from all available `tags()`. Clicking narrows the list; multiple chips AND together.

**Part C — Search field.** Text input filters by `name()` substring (case-insensitive, no button required). Composes with tag chips.

**Part D — `tags()` on concrete modules.** Implement meaningful tags on all effect/modifier/layout/driver modules (e.g. `{"2d", "noise"}`, `{"1d", "beat"}`).

**Definition of Done:**

- Child picker for `EffectsLayer` shows only effect modules; root picker shows only root-capable modules
- Tag chips + search both filter correctly and compose
- All existing modules have at least one tag

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 5 — 2D Effects: Game of Life, Noise, Distortion {#sprint-5}

### Scope

**Goal:** three more 2D effects — the first ported from MoonLight, two new.

**Part A — `GameOfLifeEffect`.** Conway's rules; one generation per tick. Controls: `seed`, `wraparound`, `color`. Resets when the grid dies or goes static. Port from MoonLight. Test: glider pattern propagates diagonally over 4 generations.

**Part B — `NoiseEffect2D`.** Perlin noise in (x,y,t) space using FastLED `inoise8`. Controls: `scale`, `speed`.

**Part C — `DistortionWaves2D`.** WLED-ported interfering sine waves on both axes. Controls: `frequency_x`, `frequency_y`, `speed`.

**Definition of Done:**

- Three effects registered; each runs correctly on a 16×16 panel
- `GameOfLifeEffect` glider test passes
- Footprint delta ≤ 10 KB flash total for all three

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 6 — Art-Net Out {#sprint-6}

### Scope

**Goal:** first real output protocol — Art-Net over UDP, working on PC and ESP32 with no GPIO pins required. Uses `pal::udp_send` from Sprint 1.

**Part A — `ArtNetOutModule`.** Sends DMX-512 frames (512 channels per universe) via Art-Net UDP. Controls: `universe`, `ip` (broadcast or unicast), `enabled`. Maps `DriverLayer` pixel data to DMX channels (RGB × pixels). Postpone pin-based LED drivers (WS2812, SK6812) to a future release — PC has no pins.

**Part B — Network UDP live test.** Sender (PC) + receiver (ESP32) on the lab rack. `ArtNetOutModule` on sender → packet capture on receiver. Verify frame delivery and timing at 40 Hz across the LAN. Document results in the sprint result section.

**Definition of Done:**

- `ArtNetOutModule` sends correctly formed Art-Net Poll Reply and DMX Data packets (verified with Wireshark or `artnetd`)
- Live UDP test: ≥ 95% frame delivery at 40 Hz over 60 s

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 7 — Optional System Modules {#sprint-7}

### Scope

**Goal:** system-utility modules loadable on demand; none are in the default pipeline.

**Part A — `FirmwareUpdateModule`.** OTA firmware update via HTTP (`/api/ota`); progress bar showing upload %; reboots on completion.

**Part B — `TasksModule`.** Lists FreeRTOS tasks (name, core, priority, stack watermark) as read-only display controls. Useful for diagnosing CPU affinity after Sprint 2 dual-core changes.

**Part C — `FileManagerModule`.** Browse and delete files on LittleFS/SPIFFS. Shows used/free space; lists `state/*.json`; delete individual files or wipe all state.

**Definition of Done:**

- All three modules loadable via the module picker; not present by default
- `FirmwareUpdateModule` successfully OTA-flashes an ESP32; progress bar updates during upload
- `TasksModule` shows correct core assignments from Sprint 2
- `FileManagerModule` lists, previews, and deletes state files

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 8 — Logging Refactor + Community Branding {#sprint-8}

### Scope

**Part A — Logging refactor.** `GET /api/system` already provides structured data. Extend:

- Remove info-level `Serial.println` calls from hot-path code.
- Add `GET /api/log` endpoint: ring buffer of the last 100 log lines, queryable by level.
- Serial output kept for boot diagnostics and fatal errors only.

**Part B — MoonModules community branding.** Persistent footer (bottom-left, collapsed by default) with links to Discord, YouTube, Reddit, and the MoonModules GitHub org.

**Definition of Done:**

- No info-level serial output during normal `loop()` execution
- `GET /api/log` returns last 100 lines; frontend log panel shows them on demand
- Community footer visible in all UI states; links confirmed correct

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 9 — Revisits {#sprint-9}

### Scope

**Goal:** four open design questions, each with a documented decision.

**Revisit A — Default-value icon.** The ↺ icon (R3 Sprint 2) shows drift from default. Verify it sources defaults from `Module::setup()` compile-time values rather than `modulemanager.json` initial values. Fix if they differ.

**Revisit B — `loop` vs `runLoop` naming.** Audit consistency of `loop` / `runLoop` / `setup` / `runSetup` across `Module`, `StatefulModule`, and `Scheduler`. Rename if a clearer convention exists.

**Revisit C — `ProducerModule` / `ConsumerModule` for core affinity.** Revisit whether lean marker bases are cleaner than the `core` field in `modulemanager.json` for routing to FreeRTOS core assignments — especially now that dual-core is live (Sprint 2). Document the decision; implement if marker bases win.

**Revisit D — Auto-setup guard.** Confirm the `!hasDriver && !hasEffects` auto-setup (R3 Sprint 4) still fires correctly after Sprint 2 dual-core changes and any module renames during development.

**Definition of Done:**

- Each revisit has a written decision in `docs/developer-guide/architecture.md`
- Any code changes have tests and pass CI

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 10 — Rough Ideas + ESP32-P4 {#sprint-10}

### Scope

**Goal:** explore two rough ideas and land ESP32-P4 as a third supported hardware target. With PAL v1 in place (Sprint 1), adding P4 is mostly a CI job addition.

**Rough Idea A — Per-sprint progress indicator.** Each sprint gets a visual summary of visible (user-facing) vs. invisible (refactor/test) improvements. Evaluate whether this adds navigational value in the release docs; implement if yes.

**Rough Idea B — Per-module WebGL window.** Each module card could embed a miniature WebGL preview showing only that module's pixel output before compositing. Investigate feasibility (canvas per card vs. shared canvas with module selector); prototype if feasible.

**ESP32-P4.** Add `[env:esp32p4]` to `platformio.ini`. Key difference from S3: no onboard WiFi — `NetworkModule` shows `"not available"` rather than crashing (PAL isolates the capability check). Add `esp32p4` CI compile job.

**Definition of Done:**

- Each rough idea has a written feasibility note; at least one ships as a feature or is promoted to backlog with rationale
- `[env:esp32p4]` compiles cleanly; CI job green
- `NetworkModule` degrades gracefully on P4

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Release 4 Backlog

- **Palette system.** `PaletteModule` with 7 FastLED presets; global palette + per-effect override. Pick up in R5 alongside modifiers.
- **Multi-panel grid.** `LayoutMultiPanel` composing multiple panels on separate pins. Pick up when multi-panel hardware is available for testing.
- **Per-layer brightness / fade.** Each `EffectsLayer` gets a `brightness` slider; adding/removing a layer fades over 500 ms. From the original moonlight-scope plan — pick up in R5.
- **Solo / mute / rename / collapse per layer.** DAW-style layer controls. From the original moonlight-scope plan — pick up in R5.
- **Rings + Wheel layouts.** For concentric and radial fixtures. Pick up for R5 fixture work.
- **Art-Net in as an effect.** `NetworkInEffect` fills pixels from incoming Art-Net/DDP frames. Requires Sprint 6 to land first.
- **Bounded-layer efficient pixel iteration.** Pick up if Sprint 3 profiling shows the full-canvas clip loop is hot.
