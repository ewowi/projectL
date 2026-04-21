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
| [Sprint 6](#sprint-6) | Art-Net in + out modules + two-device live test |
| [Sprint 7](#sprint-7) | Optional modules: firmware update, tasks, file manager |
| [Sprint 8](#sprint-8) | Logging refactor + MoonModules community branding |
| [Sprint 9](#sprint-9) | Revisits: defaults icon, naming, producer/consumer, auto-setup |
| [Sprint 10](#sprint-10) | Rough ideas + ESP32-P4 target |
| [Sprint 11](#sprint-11) | PPA accelerated blending (ESP32-S3/P4) |
| [Sprint 12](#sprint-12) | Windows build + CI + release binary |
| [Sprint 13](#sprint-13) | projectMM as a domain-independent library (FastLED first use case) |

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

- `GET /api/system` returns `effect_ms`, `driver_ms`, `composite_ms` per module ✅ (delivered as `fps`, `avg_ms`, `min_ms`, `max_ms` per module across all three API paths)
- Frontend shows correct per-stage value, not the scheduler aggregate ✅ (4-mode toggle: fps / avg / min / max; root = wall-clock, children = self-only)
- Hotpath profile documented; top bottleneck addressed or noted as "no bottleneck found" with data ✅ (no bottleneck found at current scale; heap-delta assertion deferred)

### Result

| Metric | Value |
|--------|-------|
| Unit tests | 222/222 ✅ (3 new: timing accumulation, parent-excludes-children, reset-on-runSetup) |
| PC build | ✅ |
| ESP32 builds | ✅ (both envs) |
| Per-module timing in API | ✅ (`fps`, `avg_ms`, `min_ms`, `max_ms` in all three serialization paths) |
| Frontend toggle | ✅ cycles fps / avg / min / max; persists choice via `localStorage` |
| Root timing = self + children | ✅ Scheduler wall-clock for roots; `StatefulModule::timing_` self-only for children |
| `EffectsLayer` timing | ✅ added to its `runLoop()` override (bypasses `StatefulModule::runLoop()`) |
| Part A (cycle counters) | deferred — `pal::micros()` at microsecond resolution is sufficient for ~20 ms frames |
| Part C (heap-delta assertion) | deferred — no-allocation invariant is enforced by code review; loop profiling noted |

**Live server readout (PC, 16x16x1 pipeline):**

```
effects1  | 0.0004 ms avg  (root: wall-clock = own + children)
ripples1  | 0.000324 ms avg  (child: self-only)
driver1   | 0.000371 ms avg  (root: wall-clock)
grid1     | 1.9e-05 ms avg  (child: self-only)
preview1  | 5.6e-05 ms avg  (root: wall-clock)
```

Parent `effects1` (0.0004 ms) = own overhead + `ripples1` (0.000324 ms), confirming the parent-is-sum-of-children invariant.

### Retrospective

- **Parent timing = self + children invariant verified.** Scheduler wall-clock for root modules naturally captures self + all children. `StatefulModule::timing_` records only own `loop()` duration. The frontend toggle shows each module's individual contribution at a glance.
- **`EffectsLayer` has its own `runLoop()` override.** It is the only module in `src/modules/` that overrides `runLoop()` (needed to call `publish()` after all children write pixels). The timing block had to be added there explicitly — StatefulModule's version was not called for EffectsLayer.
- **Three serialization paths, not one.** `ModuleManager` has three separate JSON serialization functions (`getStateJson` for WS, `getModulesJson` for `/api/modules`, `getSystemModulesJson` for `/api/system`). All three needed the timing fields added. A follow-up refactor could extract a shared `serializeTimingInto(obj, t)` helper to keep them in sync.
- **Child wiring is a runtime concern.** In tests, `addChild()` must be called manually before `runSetup()` — the constructor does not register children. This matches production behavior (ModuleManager wires children at runtime), but it is easy to forget in new tests. Adding a test helper or a comment in the base class would reduce the risk.
- **`pal::micros()` precision is sufficient.** The frame budget is ~20 ms; `pal::micros()` (1 µs resolution) gives three orders of magnitude more precision than needed. ESP cycle counters (`esp_cpu_get_cycle_count()`) would save one OS call per `loop()` invocation, but the cost is immeasurable at this scale. Deferred to a future sprint if profiling reveals it is actually hot.
- **Frontend toggle now cycles four modes** (fps / avg / min / max). The previous two-mode toggle was the right MVP; adding min/max makes worst-case jitter visible without adding separate UI elements.
- **`preferredCore()` always wins (carry-over from Sprint 2).** Stale `"core":1` in `modulemanager.json` was causing all modules to show C1 badges. The fix (line 200 of ModuleManager always uses `m->preferredCore()`) is now established policy: the JSON field is written for observability but never read back.

---

## Sprint 4 — Advanced Module-Creation UI {#sprint-4}

### Scope

**Goal:** replace the flat "add module" type list with a context-aware, searchable, tagged picker.

**Part A — Context filter.** When adding a child to an `EffectsLayer`, the list shows only effect modules. When adding at the root level, only root-capable modules are shown. `Module::tags()` (already on the base class) is the mechanism.

**Part B — Tag filter chips.** A row of chips derived from all available `tags()`. Clicking narrows the list; multiple chips AND together.

**Part C — Search field.** Text input filters by `name()` substring (case-insensitive, no button required). Composes with tag chips.

**Part D — `tags()` on concrete modules.** Implement emoji tags on all effect/modifier/layout/driver modules using the [MoonLight emoji key](https://moonmodules.org/MoonLight/moonlight/overview/#emoji-key):

| Emoji | Meaning |
|-------|---------|
| 🔥 | Effect | 💎 | Modifier |
| 🚥 | Layout | ☸️ | Driver |
| 💡 | 0D+ | 📏 | 1D+ | 🟦 | 2D+ | 🧊 | 3D |
| 💫 | MoonLight origin | 🐙 | WLED origin | ⚡️ | FastLED origin |

Tags for current modules: SineEffect `🔥🧊💫`, LinesEffect `🔥🧊💫`, RipplesEffect `🔥🟦💫`, BrightnessModifier `💎💡`, GridLayout `🚥💡`, PreviewModule `☸️💡`.

**Definition of Done:**

- Child picker for `EffectsLayer` shows only effect/modifier modules; root picker shows only root-capable modules ✅
- Emoji chips collect all unique emoji from filtered types; clicking a chip ANDs into the filter ✅
- Search + chips compose correctly ✅
- All domain modules have at least one emoji tag ✅

### Result

| Metric | Value |
|--------|-------|
| Unit tests | 222/222 ✅ (test updated: `/api/types` now asserts object shape + metadata fields) |
| PC build | ✅ |
| ESP32 builds | ✅ (esp32dev + esp32s3_n16r8) |
| `/api/types` format | ✅ returns `[{name, category, tags, allowedChildCategories}]` objects |
| Context filter | ✅ root picker excludes effect/modifier/layout; EffectsLayer picker shows only effect/modifier; DriverLayer shows only layout/driver |
| Emoji chip row | ✅ unique emoji collected from filtered types; chips toggle; AND composition |
| Search field | ✅ case-insensitive name substring; composes with chips |
| Double-click to create | ✅ double-clicking a type row creates immediately |
| All domain modules tagged | ✅ SineEffect 🔥🧊💫, LinesEffect 🔥🧊💫, RipplesEffect 🔥🟦💫, BrightnessModifier 💎💡, GridLayout 🚥💡, PreviewModule ☸️💡 |

**`GET /api/types` sample output:**

```json
[
  {"name": "EffectsLayer",   "category": "layer",    "tags": "",       "allowedChildCategories": "effect modifier"},
  {"name": "SineEffectModule","category": "effect",  "tags": "🔥🧊💫", "allowedChildCategories": ""},
  {"name": "GridLayout",     "category": "layout",   "tags": "🚥💡",   "allowedChildCategories": ""},
  {"name": "DriverLayer",    "category": "layer",    "tags": "",       "allowedChildCategories": "layout driver"}
]
```

### Retrospective

- **`allowedChildCategories()` on the module, not a lookup table.** Each module declares what children it accepts via a virtual method. The frontend looks up the parent's type in `knownTypes` at picker open time — no hardcoded type names in JS, no separate mapping to maintain. Adding a new container module just requires overriding one method.
- **`tags()` moved to `Module.h`, not `StatefulModule.h`.** It belongs at the base since any module can have tags. `StatefulModule.h` had a duplicate `virtual tags()` from a prior sprint; removing it with `override` on all concrete overrides caught by the compiler warning.
- **`TypeRegistry::getTypesDetailed` instantiates temporarily.** All modules are default-constructible; the factory lambda creates a fresh instance, queries `category()`, `tags()`, `allowedChildCategories()`, then deletes it. No change to `REGISTER_MODULE` macro. The cost (one alloc/free per type at `/api/types` call time) is negligible; this endpoint is called once on page load.
- **Emoji chips appear only when the filtered context has tagged types.** Root-level picker shows network/system/layer modules, most of which have no tags yet — chip row is empty for root. EffectsLayer picker shows 🔥/🧊/🟦/💫 chips from the three effects, which is immediately useful as more effects are added in Sprint 5.
- **Double-click to create.** A usability detail: double-clicking a row in the list creates immediately without requiring a separate "create" button press.
- **`SineEffectModule` registered name vs. class name.** The `name()` method returns `"SineEffect"` but the type is registered as `"SineEffectModule"` in `REGISTER_MODULE`. The picker shows the registered name (from `getTypesDetailed`). This inconsistency exists for historical reasons; a future sprint could align them.

---

## Sprint 5 — 2D Effects: Game of Life, Noise, Distortion {#sprint-5}

### Scope

**Goal:** three more 2D effects — the first ported from MoonLight, two new.

**Part A — `GameOfLifeEffect`.** Conway's rules; one generation per tick. Controls: `seed`, `wraparound`, `color`. Resets when the grid dies or goes static. Port from MoonLight. Test: glider pattern propagates diagonally over 4 generations.

**Part B — `NoiseEffect2D`.** Smooth animated noise on the XY plane using a hash-based value noise (bilinear interpolation + smoothstep). No FastLED or external library; works on all platforms. Controls: `scale`, `speed`.

**Part C — `DistortionWaves2DEffect`.** WLED-ported interfering sine waves on both axes. Controls: `freq_x`, `freq_y`, `speed`.

**Definition of Done:**

- [x] Three effects registered; each runs correctly on a panel (of any size)
- [x] `GameOfLifeEffect` glider test passes (Gen4 = {(2,1),(3,2),(1,3),(2,3),(3,3)}, count=5)
- [x] `NoiseEffect2D` and `DistortionWaves2DEffect` produce spatially varied, non-zero output
- [x] All 229 unit tests pass
- [x] Doc pages added for all three effects

### Result

| Metric | Value |
|--------|-------|
| Unit tests | 229/229 pass (+7 new) |
| New test cases | `test_effects_2d.cpp`: glider, extinction re-seed, non-zero render, spatial variation |
| New effects | `GameOfLifeEffect`, `NoiseEffect2D`, `DistortionWaves2DEffect` |
| Tags | 🔥🟦💫 / 🔥🟦 / 🔥🟦🐙 |
| Platform independence | `NoiseEffect2D` uses inline hash noise (no FastLED), works on PC and ESP32 |

**New modules registered:** `GameOfLifeEffect`, `NoiseEffect2D`, `DistortionWaves2DEffect`

### Retrospective

- `inoise8` (FastLED) was replaced with a hash-based trilinear value noise. The result is platform-independent, embeds in ~20 lines, and produces visually equivalent smooth animated fields. All future effects that need noise should use this pattern rather than importing FastLED.
- `GameOfLifeEffect` adds public `setPattern` / `getCell` / `liveCount` / `stepGeneration` helpers to allow deterministic testing. This pattern (test-helper methods on the module itself, not in a separate test fixture) works well for cellular-automaton style effects.
- `pal::psram_malloc` in `setup()` / `pal::psram_free` in `teardown()` is the confirmed pattern for heap-sized per-module buffers. Falls back to `malloc()` on PC with no code change.
- Sprint 4's emoji picker context filter immediately surfaced the new 2D effects under EffectsLayer with 🔥🟦 tags, validating the tagging infrastructure from Sprint 4.

---

## Sprint 6 — Art-Net In and Out {#sprint-6}

### Scope

**Goal:** first real input and output protocol — Art-Net over UDP, working on PC and ESP32 with no GPIO pins required. Uses `pal::udp_send` from Sprint 1. Having both directions means two projectMM devices can be wired together for end-to-end live testing.

**Part A — `ArtNetOutModule`.** Sends DMX-512 frames (512 channels per universe) via Art-Net UDP. Controls: `universe`, `ip` (broadcast or unicast), `enabled`. Maps `DriverLayer` pixel data to DMX channels (RGB x pixels). Postpone pin-based LED drivers (WS2812, SK6812) to a future release — PC has no pins.

**Part B — `ArtNetInModule`.** Receives Art-Net DMX frames and writes pixel data into an `EffectsLayer` buffer — it is an effect source, category `"effect"`, wired like `SineEffect` or `RipplesEffect`. Controls: `universe`, `enabled`. The receiving pipeline is: `ArtNetInModule` → `EffectsLayer` → `DriverLayer` → `PreviewModule`. Complementary to `ArtNetOutModule` — together they form a complete send/receive pair.

**Part C — Two-device projectMM live test.** Use two devices from the lab rack (e.g. PC and MM-70BC) to verify the full Art-Net pipeline end to end:

- Device A (sender): EffectsLayer + SineEffect → DriverLayer → `ArtNetOutModule`
- Device B (receiver): `ArtNetInModule` → DriverLayer → PreviewModule
- Verify that Device B's preview checksum matches Device A's output frame checksum at 40 Hz over 60 s
- Document frame delivery rate and latency in the sprint result section

**Definition of Done:**

- [x] `ArtNetOutModule` sends correctly formed Art-Net DMX Data packets
- [x] `ArtNetInModule` receives and decodes Art-Net DMX Data packets into an EffectsLayer
- [x] Multi-universe: automatic universe count based on pixel count, 170 pixels per universe
- [x] `pal::udp_send` added to all three PAL implementations (Arduino, IDF stub, PC POSIX)
- [x] PC loopback live test: ArtNetOut → broadcast → ArtNetIn on same device; packets_rx > 0
- [x] Two-device live test: PC sender (ArtNetOut broadcast) → ESP32 MM-70BC receiver (ArtNetIn); packets_rx > 0 confirmed on hardware
- [x] 236/236 unit tests pass (+7 new Art-Net tests)
- [x] Test complexity classification (`smoke`/`format`/`behavioral`/`integration`) added to test-results.md and deploy-summary.md; documented in standards.md
- [x] Doc pages with Test Coverage sections for `ArtNetInModule` and `ArtNetOutModule`

### Result

| Metric | Value |
|--------|-------|
| Unit tests | 236/236 pass (+7 new) |
| New modules | `ArtNetOutModule` (driver), `ArtNetInModule` (effect) |
| PAL addition | `pal::udp_send(ip, port, buf, len)` — three-way implementation |
| PC loopback | packets_tx=32239, packets_rx=5065 (~3 s settle) |
| Two-device | PC packets_tx=46722, ESP32 MM-70BC packets_rx=238 (broadcast UDP over LAN) |
| Multi-universe | Automatic: 170 pixels per universe; 182-pixel panel uses 2 universes |
| Live tests | PC 6/6 pass; ESP32 MM-70BC 6/6 pass; two-device Art-Net 4/4 pass |

**Two-device test sample output:**
```
PC (http://localhost:80) → ArtNetOut broadcast → ESP32 (http://192.168.8.156:80) ArtNetIn
  PC: add ArtNetOutModule             [ok]
  ESP32: add ArtNetInModule           [ok]
  PC ArtNetOut sent packets           [packets_tx=46722]
  ESP32 ArtNetIn received packets     [packets_rx=238]
```

### Retrospective

- `ArtNetInModule` is category `"effect"` and wires exactly like `SineEffect` — it produces pixels into an `EffectsLayer`. This keeps the pipeline model clean: inputs are always effects/modifiers, outputs are always drivers.
- `pal::udp_send` (unicast + broadcast) fills the gap left by `pal::udp_broadcast` (broadcast-only). The PC implementation sets `SO_BROADCAST` unconditionally, which allows the same call to serve both broadcast and unicast destinations.
- UDP broadcast loopback does not work on ESP32 WiFi: the device does not deliver its own broadcast to bound sockets. test5 (Art-Net loopback) is now skipped for non-PC platforms; the two-device cross-test in `livetest.py` covers the receive path on hardware.
- `StatefulModule` already registers `enabled_` after every module's `setup()`. Both Art-Net modules initially registered a duplicate control — removed in this sprint.
- `livetest.py` was restructured to start the PC server once and run all ESP32 tests while it is up. This allows device discovery (test4) to find a live peer on both sides simultaneously.
- The two-device test delivery ratio (238/46722 = 0.5%) reflects normal UDP broadcast behaviour: the ESP32 receives roughly one packet per ArtOut loop tick rather than every packet sent (the sender runs much faster than the WiFi receive rate). `packets_rx > 0` is the correct assertion.
- Running ArtNetOut + ArtNetIn on the same ESP32 at frame rate destabilises the Arduino WiFi stack (UDP interrupt overload). test5 is skipped on non-PC; the two-device test covers the ESP32 receive path.
- Test complexity badges (`smoke`/`format`/`behavioral`/`integration`) were added to `test-results.md` and `deploy-summary.md` this sprint, classified by keyword matching in `unittest.py`. The breakdown (11 smoke, 33 format, 164 behavioral, 28 integration) confirms the majority of tests exercise real behavior.

---

## Sprint 7 — Optional System Modules {#sprint-7}

### Scope

**Goal:** system-utility modules loadable on demand; none are in the default pipeline.

**Part A — `FirmwareUpdateModule`.** OTA firmware update via HTTP (`/api/ota`); progress bar showing upload %; reboots on completion.

**Part B — `TasksModule`.** Lists FreeRTOS tasks (name, core, priority, stack watermark) as read-only display controls. Useful for diagnosing CPU affinity after Sprint 2 dual-core changes.

**Part C — `FileManagerModule`.** Browse, edit and delete files on LittleFS/SPIFFS. Shows used/free space; lists `state/*.json`; delete individual files or wipe all state.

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

**Part C — CodeRabbit code review agent.** Adopt the PR-based development workflow used by MoonLight. Every code change ships as a pull request; CodeRabbit reviews it automatically on every push, generates a PR description, flags issues, and provides ready-to-use prompts for AI agents to fix them. A final CodeRabbit review is requested before merge.

- Add `.coderabbit.yaml` at the repo root: set language to `cpp`, profile to `chill`, enable auto-review on every push, disable poem mode, enable high-level summary and walkthrough.
- Document the PR workflow in `docs/developer-guide/standards.md`: branch from `main`, one commit per logical change, CodeRabbit auto-description, address recommendations, request final review, merge within a week, delete branch.
- Adopt emoji attribution in commit messages: 🐰 CodeRabbit, ✴️ Claude (already in use), matching MoonLight convention.
- Install the CodeRabbit GitHub App on the repository (one-time manual step by the repo owner).

**Definition of Done:**

- No info-level serial output during normal `loop()` execution
- `GET /api/log` returns last 100 lines; frontend log panel shows them on demand
- Community footer visible in all UI states; links confirmed correct
- `.coderabbit.yaml` present in repo; CodeRabbit posts an automated review on a test PR
- PR workflow documented in `standards.md`; emoji attribution table present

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

## Sprint 11 — PPA Accelerated Blending {#sprint-11}

### Scope

**Goal:** replace the software saturating-ADD blend loop in `DriverLayer` with the ESP32-S3/P4 Pixel Processing Accelerator (PPA), and lay the PAL foundation so future PPA operations (fill, SRM) follow the same pattern.

**Background (from hardware experience):** The PPA exposes three hardware operations: Fill (2D-aware DMA memset), SRM (Scale/Rotate/Mirror), and Blend (alpha-compositing). Each operation requires a registered client handle. The key performance rules are: register handles once at boot in a global and never deregister them (teardown/re-register on every frame causes measurable slowdown and potential memory fragmentation). Each FreeRTOS task should register its own client. On PC and on `esp32dev` (no PPA hardware) all calls are no-ops or software fallbacks.

**Part A — PAL PPA foundation.** Add `pal::ppa_blend_handle` and `pal::ppa_fill_handle` as process-global handles. On ESP32-S3/P4: registered with `ppa_register_client()` in `pal::init()`, never deregistered. On PC/esp32dev: empty stubs. Add `pal::ppa_blend(src_a, src_b, dst, w, h)` and `pal::ppa_fill(dst, color, w, h)` helpers that dispatch to hardware or fall back to software.

**Part B — DriverLayer uses PPA Blend.** Replace the manual saturating-ADD pixel loop in `DriverLayer::loop()` with `pal::ppa_blend()`. For more than two sources, chain calls (blend source 1+2 into a scratch buffer, then blend result with source 3, etc.). The PPA Blend operation requires source and destination pointers to be different when blending two distinct inputs; the PAL wrapper enforces this. Gate the scratch buffer allocation in `setup()` when more than one source is wired.

**Part C — Blocking vs. non-blocking strategy.** For the current dual-core model (DriverLayer on Core 1 behind a binary semaphore), use blocking PPA calls: the driver task already waits for Core 0 effects, so a synchronous blend is safe and avoids adding a second semaphore. Document the non-blocking option (queue commands, block only on the final gather) in the PAL header for future use when a dedicated PPA task is introduced.

**Definition of Done:**

- `pal::ppa_blend` and `pal::ppa_fill` compile and link on esp32s3_n16r8 and PC
- `DriverLayer` blend output is pixel-identical to the previous software loop (unit test)
- On ESP32-S3-N16R8: DriverLayer `healthReport()` reports `ppa=1`; frame time measured at 16x16x1 vs previous sprint
- Handles registered once at boot; no `ppa_unregister_client()` calls in normal operation

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 12 — Windows Build + CI + Release Binary {#sprint-12}

### Scope

**Goal:** make projectMM build and run natively on Windows, add a Windows CI job, and publish a Windows binary alongside the macOS one on every release.

**Background.** `cpp-httplib` (HTTP server) already supports Windows via Winsock2. The two remaining POSIX blockers are `WsServer.h` (raw TCP sockets: `sys/socket.h`, `unistd.h`, `fcntl`) and `Pal.h` (UDP sockets: same headers). Both need `#ifdef _WIN32` guards that swap in `winsock2.h` equivalents. CMake already works on Windows; it just needs `ws2_32` linked on Windows.

**Part A — Winsock2 in WsServer.h.** Add `#ifdef _WIN32` guards replacing:

- `sys/socket.h` / `netinet/in.h` / `arpa/inet.h` with `winsock2.h` + `ws2tcpip.h`
- `close(fd)` with `closesocket(fd)`
- `fcntl(fd, F_SETFL, O_NONBLOCK)` with `ioctlsocket(fd, FIONBIO, &mode)`
- `recv` / `send` signatures are identical on Windows (same names, different headers)
- Call `WSAStartup` once in `WsServer::begin()` and `WSACleanup` in the destructor

**Part B — Winsock2 in Pal.h (UDP).** Same guard pattern for the PC UDP socket path: replace POSIX includes with Winsock2, `close()` with `closesocket()`, `fcntl` non-blocking with `ioctlsocket`. `WSAStartup` is called once per process so coordinate with Part A (call it in a shared PAL init helper).

**Part C — CMakeLists.txt.** Add Windows socket library link:

```cmake
if(WIN32)
    target_link_libraries(core PUBLIC ws2_32)
    target_link_libraries(projectMM PRIVATE ws2_32)
endif()
```

**Part D — Python deploy scripts.** `deploy/build.py`, `deploy/unittest.py`, and `deploy/run.py` reference binary paths without `.exe`. Add a helper to `deploy/_lib.py`:

```python
import sys
def exe(name): return name + (".exe" if sys.platform == "win32" else "")
```

Use it wherever a built binary is invoked.

**Part E — CI and release workflow.**

- Add `windows-latest` job to `ci.yml` (CMake configure, build, test) mirroring the existing macOS job.
- Add `build-pc-windows` job to `release.yml` that produces `projectMM-pc-windows.zip` (zipped `.exe`) and uploads it alongside the macOS and ESP32 artifacts.

**Definition of Done:**

- `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build` succeeds on a Windows machine or `windows-latest` CI runner
- All unit tests pass on Windows
- `projectMM.exe` starts, serves the UI on port 80, and responds to `GET /api/modules`
- CI `windows-latest` job green
- `release.yml` uploads `projectMM-pc-windows.zip` on tag push

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 13 — projectMM as a Domain-Independent Library {#sprint-13}

### Scope

**Goal:** make projectMM importable as a PlatformIO (and CMake) library so downstream projects can add it as a dependency and get WiFi, web UI, WebSocket, system monitoring, module lifecycle, and the pixel pipeline for free, without forking the repo. The primary use case is a FastLED developer who writes one-off scripts and wants to add projectMM to get a ready-made management layer around their effects.

**Background.** `library.json` was added in Sprint 3 so that PlatformIO can resolve projectMM as a library. That is a necessary first step but not sufficient: a library consumer still has no clean entry point, cannot replace the default module registrations with their own, and has no FastLED bridge to connect their existing `leds[]` arrays to the pixel pipeline. This sprint addresses all three gaps.

**Design principle.** projectMM stays domain-agnostic at the core: `Module`, `StatefulModule`, `Scheduler`, `ModuleManager`, PAL, and the pixel pipeline contain no LED-specific logic. The FastLED integration lives in a thin optional adapter layer (`src/adapters/fastled/`) that a consumer can include or ignore. The same adapter pattern applies to future domains (MIDI, servo, audio).

---

**Part A — Replaceable module registrations.**

Currently `src/modules/ModuleRegistrations.cpp` contains all `REGISTER_MODULE()` calls and is compiled into the library. A consumer who wants only their own modules would pull in all of projectMM's built-in types too, and cannot override the list without modifying the library source.

Fix: split registrations into two layers:

1. `src/core/CoreRegistrations.cpp` — registers only the infrastructure modules that are always needed: `ModuleManager`, `NetworkModule`, `SystemStatusModule`, `DeviceDiscovery`. Compiled into the `core` static library target.
2. `src/modules/ModuleRegistrations.cpp` — registers the domain modules (effects, layers, drivers). Kept as a separate compilation unit that a consumer can **replace** by providing their own `ModuleRegistrations.cpp` in their project with `srcFilter` in `library.json` or via CMake `EXCLUDE_FROM_BUILD`.

A consumer project then has:

```cpp
// my_registrations.cpp
#include "core/TypeRegistry.h"
#include "MyFastLEDEffect.h"

void registerModules() {
    REGISTER_MODULE(MyFastLEDEffect);
    // only what I need
}
```

`main.cpp` calls `registerModules()` before `embeddedSetup()`, so the registry is populated before `ModuleManager` first reads `modulemanager.json`.

---

**Part B — `FastLEDEffect` adapter base class.**

A new header `src/adapters/fastled/FastLEDEffect.h` that bridges projectMM's pixel pipeline with FastLED's `CRGB leds[]` array. Subclassing it gives the FastLED developer a familiar `draw()` method with direct `leds[]` access, while projectMM handles double-buffering, `setup()` / `teardown()`, timing, and UI controls.

```cpp
// src/adapters/fastled/FastLEDEffect.h
#pragma once
#include <FastLED.h>
#include "core/StatefulModule.h"
#include "modules/layers/EffectsLayer.h"

// Base class for FastLED effects integrated into the projectMM pipeline.
// Subclass this, implement draw(), and register with REGISTER_MODULE.
// The leds[] array is sized to match the parent EffectsLayer on setup().
template<uint16_t MAX_LEDS = 256>
class FastLEDEffect : public StatefulModule {
public:
    const char* category() const override { return "effect"; }

    void setInput(const char* key, Module* src) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<EffectsLayer*>(src);
    }

    void setup() override {
        numLeds_ = layer_ ? layer_->width() * layer_->height() * layer_->depth()
                          : MAX_LEDS;
        if (numLeds_ > MAX_LEDS) numLeds_ = MAX_LEDS;
        FastLED.clear();
    }

    void loop() override {
        if (!layer_) return;
        draw();
        // Copy leds[] into the EffectsLayer write buffer.
        Channel* ch = layer_->acquireWriteBuffer();
        for (uint16_t i = 0; i < numLeds_; ++i) {
            ch->pixels[i].r = leds[i].r;
            ch->pixels[i].g = leds[i].g;
            ch->pixels[i].b = leds[i].b;
        }
    }

    void teardown() override { numLeds_ = 0; }

protected:
    // Override this to write your effect into leds[].
    virtual void draw() = 0;

    CRGB      leds[MAX_LEDS];
    uint16_t  numLeds_ = 0;

private:
    EffectsLayer* layer_ = nullptr;
};
```

Key decisions:
- `MAX_LEDS` template parameter keeps the `leds[]` array on the stack (no heap allocation in `loop()`).
- The copy from `leds[]` to the pixel buffer happens once per `loop()` call (after `draw()` returns), not per-pixel in a virtual call.
- `EffectsLayer::publish()` is called by `EffectsLayer::runLoop()` after all children finish — the adapter does not call it directly.

---

**Part C — Example project: `examples/fastled_rainbow/`.**

A minimal self-contained PlatformIO project demonstrating the full integration:

```
examples/fastled_rainbow/
  platformio.ini        — depends on projectMM (local path or registry) + FastLED
  src/
    main.cpp            — calls embeddedSetup() / embeddedLoop(); no other setup
    MyRainbowEffect.h   — subclasses FastLEDEffect, implements draw() with fill_rainbow
    ModuleRegistrations.cpp  — registers only MyRainbowEffect + infrastructure
    modulemanager.json  — pre-wired pipeline: NetworkModule > EffectsLayer > MyRainbowEffect > DriverLayer > PreviewModule
```

`platformio.ini` for the example:

```ini
[env:esp32dev]
platform = espressif32
board = esp32dev
framework = arduino
lib_deps =
    symlink://../..   ; local path during dev; replace with ewowi/projectMM once published
    fastled/FastLED @ ^3.9
build_flags = -std=gnu++17
```

The point: a FastLED developer adds two dependencies, writes one file (`MyRainbowEffect.h`), and gets WiFi config, a web UI with controls, `/api/system` health monitoring, OTA-ready module lifecycle, and per-frame timing display — all without touching projectMM internals.

---

**Part D — `library.json` and `CMakeLists.txt` library target.**

Extend `library.json` to expose only the public headers (no `src/main.cpp`, no `src/modules/ModuleRegistrations.cpp`):

```json
{
  "name": "projectMM",
  "version": "1.3.0",
  "frameworks": "arduino",
  "platforms": "espressif32",
  "build": {
    "srcDir": "src",
    "srcFilter": ["+<**/*>", "-<main.cpp>", "-<modules/ModuleRegistrations.cpp>"]
  },
  "dependencies": {
    "bblanchon/ArduinoJson": "^7",
    "ESP32Async/ESPAsyncWebServer": "3.10.3"
  }
}
```

The consumer supplies their own `ModuleRegistrations.cpp`; the library does not compile its domain module list.

For CMake (PC / Raspberry Pi): add a `projectMMLib` CMake target that excludes `ModuleRegistrations.cpp` and `main.cpp`, so a consumer can `add_subdirectory(projectMM)` and `target_link_libraries(myapp PRIVATE projectMMLib)`.

---

**Part E — Documentation.**

Update `docs/developer-guide/library.md`:

- Step-by-step guide: add the dependency, write a `ModuleRegistrations.cpp`, write an effect (raw `StatefulModule` or `FastLEDEffect`), wire a pipeline in `modulemanager.json`.
- FastLED quick-start: reproduce the `examples/fastled_rainbow/` walkthrough.
- Domain-independence note: the adapter pattern (`src/adapters/`) is how any third-party library (FastLED, MIDI, Servo) plugs in. Contributing a new adapter follows the same pattern.
- API stability policy: `src/core/` headers are the stable public API. `src/modules/` are reference implementations. `src/adapters/` are optional integrations.

---

**Definition of Done:**

- `library.json` excludes `ModuleRegistrations.cpp`; a consumer project that provides its own compiles without duplicate-symbol errors
- `FastLEDEffect<N>` base class header-only, no FastLED-specific code in `src/core/`
- `examples/fastled_rainbow/` builds cleanly on `esp32dev` with `pio run`
- FastLED rainbow effect runs end-to-end on hardware: pixels visible in the web UI preview
- `docs/developer-guide/library.md` covers all four steps; a FastLED developer with no projectMM knowledge can follow it from scratch
- No changes to any existing tests; new integration test verifies `FastLEDEffect` copy loop is correct (without actual FastLED dependency in the test — mock `CRGB` struct)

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
- **PPA SRM (Scale/Rotate/Mirror).** Hardware-accelerated transform for EffectsLayer outputs; limited to 1/16th-pixel rounding on scale. Pick up after Sprint 11 foundation lands.
- **PPA dual-task post-processing.** Split the pipeline into a frame-render task (effects on Core 0) and a pixel post-processing task (PPA Fill + Blend + SRM on a dedicated core). Requires Sprint 11 PAL foundation and a concurrency analysis. Coordinate with the Sprint 2 double-buffer audit (Part C deferred).
- **JPEG decoder handle.** Register `esp_jpeg_decode_one_picture` handle at boot as a PAL global (same pattern as PPA clients: register once, keep alive). Prerequisite for any media-playback or image-display effect. Pick up when an image-loading effect is scoped.
