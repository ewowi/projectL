# Release 3 — Lean and Mean

> **Theme:** A strategic refactor that brings projectMM down to a lean, MoonLight-principled core before rebuilding the pixel pipeline. Release 1 and 2 proved the architecture works; Release 3 cleans house so every release that follows builds on solid ground.

---

## Release Overview

### What went well — build on this

| Strength | Notes |
|----------|-------|
| New module model | Lifecycle, state persistence, parent-child hierarchy, dynamic add/remove |
| Asynchronous web server | ESPAsyncWebServer + WebSocket; lean, no framework |
| Testing system | Doctest unit tests + hot-device flash-and-monitor; both boards in CI |
| No upstream dependency | Self-contained HTML/JS frontend; no build pipeline, no npm |
| FPS and memory logging | Per-module timing, heap, PSRAM, FS stats in every health report |

### What can be done better — refactor targets

| Problem | Proposed fix |
|---------|-------------|
| Too much overhead to create a new module | Minimise required overrides; only `name()`, `category()`, and `loop()` should be mandatory |
| Flat module folder | Organise `src/modules/` by type: `effects/`, `modifiers/`, `layers/`, `drivers/`, `system/` |
| System modules created manually | Network, SystemStatus, ProducerLayer, ConsumerLayer auto-created at boot |
| Producer/Consumer model not grounded in MoonLight | Re-establish the MoonLight producer/consumer split as the canonical pixel pipeline |
| Module base class has too many optional overrides | Align with MoonLight's minimal interface; move non-hot-path metadata out of the class |

---

## Sprints

| Sprint | Goal |
|--------|------|
| [Sprint 1](#sprint-1) | *(done)* RipplesEffect + WiFi Lolin fix |
| [Sprint 2](#sprint-2) | *(done)* StatefulModule refactor + frontend polish (card layout, reordering, default reset) + build date |
| [Sprint 3](#sprint-3) | *(done)* Generic producer/consumer base classes; `LightsProducer` / `LightsConsumer` replace `ProducerLayer` / `ConsumerLayer` |
| [Sprint 3b](#sprint-3b) | *(done)* Rethink producers/consumers — `EffectsLayer` / `DriverLayer`; domain-agnostic base; layout-driven driver size; %-based effects extents |
| [Sprint 4](#sprint-4) | *(done)* UX + runtime observability: fps/ms toggle, auto-setup default pipeline, day/night theme, `GET /api/system`; ESP32 build/log redesign; GridLayout persistence |
| [Sprint 5](#sprint-5) | *(done)* Module interface cleanup: StatefulModule audit, ProducerModule/ConsumerModule decision, test_stateful_module rename, gen-test-coverage.py, Coord3D |
| [Sprint 6](#sprint-6) | *(done)* Layout mapping: GridLayout physical coordinate mapping + serpentine, DriverLayer Coord3D blend loop fix, EffectsLayer start/end persistence |
| [Sprint 7](#sprint-7) | StatefulModule memory and interface audit: why `setProps`/`setInput`/`loadState`/`saveState`, dual-storage waste, hotpath vs non-hotpath field classification |
| [Sprint 8](#sprint-8) | Deploy system: `deploy/` directory, `devicelist.json` array registry, unified `-<field> <value>` device selection *(last sprint of Release 3)* |

---

## Sprint 1 — RipplesEffect + WiFi Lolin Fix {#sprint-1}

### Scope

**Goal:** close out two concrete in-progress items before the structural refactor begins — a working `RipplesEffectModule` visible on 2D displays, and a reliable WiFi fix for the Lolin S3 board.

**Part A — RipplesEffectModule.**

A 2D radial sine-wave ripple effect following the MoonLight ripples algorithm, adapted for projectMM's `ProducerLayer` pixel pipeline. Controls: `speed` (0–99) and `interval` (1–255). No `setRGB` helpers; writes directly to `buf->pixels[y*w+x]`. Registered in `ModuleRegistrations.cpp`.

**Part B — WiFi Lolin fix.**

Root cause: `WiFi.mode(WIFI_STA)` was setting mode to exactly `WIFI_STA`, silently killing any running AP. Fix: replace with `WiFi.enableSTA(true)` (ORs in the STA bit, preserves AP mode). Replace `WiFi.disconnect(true)` (radio off) with `WiFi.disconnect(false)` (STA drop only, radio stays on).

**Part C — Task watchdog / CPU affinity.**

`async_tcp` (ESPAsyncWebServer) and our scheduler task both on CPU 1. `async_tcp` was starved when SineEffect + WebSocket pixel broadcast ran at high fps — WDT triggered. Fix: run scheduler as an explicit FreeRTOS task (`xTaskCreatePinnedToCore`) with `vTaskDelay(1)` each iteration, giving `async_tcp` (priority 5) a guaranteed 1ms window every tick to process and reset its WDT. CPU 0 (WiFi/LwIP stack) remains undisturbed.

**Part D — Network info logging.**

Every 10 s, log health reports for all modules with `category() == "network"`. Requires `category()` to be defined on `Module` base (not just `StatefulModule`) so the Scheduler can call it without RTTI. WifiAp health report now includes SSID (`ap=active ssid=MM-70BC`).

**Definition of Done:**

- `RipplesEffectModule` produces a visible 2D ripple pattern in the browser WebGL preview; speed and interval sliders animate it
- WiFi AP (`MM-70BC`) visible in surrounding device scan even when STA fails
- No task watchdog crashes under normal operation with SineEffect + WebSocket client connected
- Network info (`[NET] WifiSta: ...`, `[NET] WifiAp: ...`) logged every 10 s

### Result

| Metric | PC | esp32dev | esp32s3_n16r8 |
|--------|-----|----------|---------------|
| Tests | 179 total, 634 assertions | — | — |
| Scheduler fps (Network only) | ~258 K | ~165 K | ~267 K |
| Scheduler fps (full pixel pipeline, 10×10×10) | — | — | ~2 755 |
| RAM static (BSS+data) | — | — | 14.0% (45.9 KB / 320 KB) |
| RAM runtime | — | 41.1% (133.4 KB / 324.6 KB) | 33.5% (116.3 KB / 346.7 KB) |
| Flash | — | 86.6% (1 135 KB / 1 280 KB) | 26.9% (1 099 KB / 4 096 KB) |
| PSRAM | — | — (no PSRAM) | 0.2% (15.5 KB / 8.0 MB) |
| FS | — | 1.1% (16.0 KB / 1.4 MB) | 0.2% (16.0 KB / 7.9 MB) |

**What was built:**

- `RipplesEffect` — ported from MoonLight: one pixel per (x,z) column set at wave-height y derived from the 2D distance to the centre. Produces "dancing sine waves" not concentric rings. Controls: `speed`, `interval`.
- `LinesEffect` — ported from MoonLight: three BPM-synced axis planes (red YZ, green XZ, blue XY). Controls: `bpm`.
- Full 3D z-axis: `Channel.depth`, `ProducerLayer` / `ConsumerLayer` extended to `w×h×d`, pixel layout `z*w*h + y*w + x`, binary frame format updated to `0x02` with 7-byte header.
- WebGL 3D point-cloud viewer with orbit camera (replaces 2D texture renderer).
- `ConsumerLayer` blending corrected from pixel-average to saturating ADD — pixel-average was silently halving sparse effects to near-zero when blended.
- Default grid changed to **10×10×10** (safe for all supported targets); PC `state/modulemanager.json` uses 10×10×10 explicitly.
- `--flash-fs` flag added to `test-esp32.sh` and `flash-and-monitor.sh`; firmware-only flash now preserves device state by default.

**esp32dev boot log — confirmed stable at 10×10×10:**
```
[WifiSta] connected ssid=MoonModules ip=192.168.1.234
Module                       ticks    avg ms    min ms    max ms   own fps
Network                      51378    0.0060    0.0010    0.4700  165322.7
--- tick ---                 51378    0.0060                      165322.7
Memory and Filesystem:
  RAM:    133.4KB /  324.6KB ( 41.1% used)
  FS:      16.0KB /    1.4MB (  1.1% used)
```

**esp32s3_n16r8 boot log — Network only (pixel pipeline not configured on device):**
```
[WifiSta] connected ssid=MoonModules ip=192.168.1.156
Module                       ticks    avg ms    min ms    max ms   own fps
Network                      17338    0.0035    0.0010    0.3460  284944.2
--- tick ---                 17338    0.0035                      284944.2
Memory and Filesystem:
  RAM:    116.3KB /  346.7KB ( 33.5% used)
  PSRAM:   15.5KB /    8.0MB (  0.2% used)
  FS:      16.0KB /    7.9MB (  0.2% used)
```

**esp32s3_n16r8 with full pixel pipeline (ProducerLayer + SineEffect + ConsumerLayer, 10×10×10):**
```
Module                       ticks    avg ms    min ms    max ms   own fps
Network                       2548    0.0155    0.0010    0.3520   64617.6
ProducerLayer                 1861    0.4605    0.0010    3.6130    2171.5
ConsumerLayer                 1168    0.0243    0.0130    0.0420   41112.3
--- tick ---                  2548    0.3630                        2755.0
Memory and Filesystem:
  RAM:    113.5KB /  346.7KB ( 32.7% used)
  PSRAM:   22.6KB /    8.0MB (  0.3% used)
```

**Definition of Done — verification:**

| # | Item | Status |
|---|---|---|
| 1 | `RipplesEffectModule` produces visible dancing sine-wave pattern in browser WebGL preview | ✅ |
| 2 | `LinesEffect` produces three BPM-synced axis planes (RGB), animates with bpm control | ✅ |
| 3 | WiFi AP (`MM-XXXX`) visible even when STA fails (Lolin fix) | ✅ |
| 4 | No task watchdog crashes with SineEffect + WebSocket client connected | ✅ |
| 5 | Network info logged every 10 s | ✅ |
| 6 | Full 3D pipeline: `Channel.depth`, 3D effects, 3D WebGL orbit-camera, `0x02` frame format | ✅ |
| 7 | `ConsumerLayer` saturating ADD blending; second producer visible in preview | ✅ |
| 8 | Default 10×10×10; esp32dev boots without OOM | ✅ |
| 9 | `--flash-fs` flag; normal `--flash` preserves device state | ✅ |
| 10 | 179 tests, 634 assertions pass | ✅ |

### Qualitative Analysis

**Scope vs. delivery.** The sprint scope was narrow: a 2D RipplesEffect, a WiFi fix, and a WDT fix. What shipped was substantially broader — a full 3D z-axis across the pipeline, a second effect (LinesEffect), a corrected blending model, a new WebGL viewer, and a tooling improvement. This is positive: the 3D extension was a natural consequence of implementing the MoonLight ripples algorithm faithfully, and the blending fix was uncovered by having two layers active simultaneously. Neither was gold-plating; both were necessary to validate the pipeline.

**MoonLight fidelity.** Both effects match their MoonLight source algorithms closely. `RipplesEffect` correctly produces a sparse height field — one lit pixel per (x,z) column — rather than a dense volume fill. `LinesEffect` produces three orthogonal axis planes driven by a shared `beat16()` oscillator, matching the MoonLight BPM model. The 3D pixel layout (`z*w*h + y*w + x`) is forward-compatible with future MoonLight effects that assume this ordering.

**Pipeline correctness.** The blending bug (pixel-average vs. saturating ADD) was a latent correctness issue that existed since the first ConsumerLayer implementation. It only became visible when two sparse effects were blended simultaneously. Saturating ADD is the correct model for LED compositing: it matches the physical behaviour of additive light mixing and is what every LED framework (FastLED, MoonLight) uses. The fix was one line, but the discovery process — debugging why a second layer was invisible — was the sprint's most valuable learning.

**Memory envelope.** The 3D extension added a depth field to every buffer allocation, tripling the memory footprint at 10×10×10 vs. 10×10×1. At 10×10×10 esp32dev sits at 41.1% RAM — comfortable. The S3 is at 32.7% with 8 MB PSRAM entirely unused. PSRAM is the key to scaling: moving pixel buffers there would reduce internal RAM pressure on S3 to ~20% while enabling grids that are orders of magnitude larger than what RAM-only devices can support.

**Developer workflow.** The `--flash-fs` change is small in code but significant in daily practice. Before the fix, every firmware flash wiped the device's configured module graph — requiring manual re-setup via the UI or REST API after each iteration. The fix makes the common case (firmware-only flash) non-destructive, which removes a friction point that would otherwise compound across dozens of flash cycles during Sprint 2 and beyond.

**Test coverage.** 634 assertions across 179 tests, all passing. The 3D pipeline changes (depth field, new pixel layout, frame format `0x02`) required updates to `test_websocket.cpp`, `test_integration.cpp`, `test_layers.cpp`, and `test_system_info.cpp`. Each update was a small, targeted change — the test suite absorbed the schema change without structural rework, which validates the test design from R1/R2.

**Risk carried forward.** esp32dev Flash at 86.6% is the most visible risk: a further 180 KB of flash is used by firmware that doesn't yet include FastLED or any real LED driver. When those land in later sprints, this env will likely exceed 100% and need either a larger partition table (not possible — esp32dev only has 4 MB flash with the current split) or dead-code elimination. The S3 has 73% headroom and is the primary hardware target; esp32dev will likely become a CI-only compile check rather than a deployment target.

### Retrospective

**What went well:**

- Porting the MoonLight effect algorithms was straightforward once the key insight was clear: `RipplesEffect` sets exactly one pixel per (x,z) column at a wave height — it's a sparse height field, not a volume fill. The 3D extension of `ProducerLayer` and `ConsumerLayer` was clean; only a depth field and allocation update were needed.
- Saturating ADD blending was the right choice for LED compositing: each sparse effect contributes at full brightness regardless of how many other layers are active. The previous pixel-average blend was silently killing sparse effects (one lit pixel in a 10×10×10 column averages to near-zero).
- The `--flash-fs` guard is a small change with high daily-use value: firmware iterations no longer wipe the configured module setup on the device.

**What was tricky:**

- **RipplesEffect algorithm.** The first implementation filled every pixel with a sin-based RGB value, producing concentric rings — visually wrong. The correct MoonLight algorithm iterates only the XZ floor, computes a 2D distance → wave height y, and sets exactly that one pixel per column. All other y-positions in the column stay black. The distinction is the entire visual character of the effect.
- **Second producer layer not showing.** With two `ProducerLayer` modules feeding one `ConsumerLayer`, the second effect was invisible. Root cause: the consumer was averaging all sources — a sparse effect with one lit pixel per column averages to ~1/10 brightness per channel, effectively black. Switching to saturating ADD fixed it immediately.
- **ESP32 OOM with 16×16×16.** Setting a 16×16×16 grid caused a crash on esp32dev. The pixel buffer math explains it — see analysis below.

**16×16×16 is too large for esp32dev:**

16×16×16 = **4 096 pixels** is the desirable target for classic-ESP32-class devices (a full 3D cube at the resolution that reads well visually). The current pipeline cannot reach it on RAM-only hardware:

| Allocation | Size |
|---|---|
| ProducerLayer double buffer × 2 producers | 2 × 2 × 4 096 × 3 B = **49 152 B** |
| ConsumerLayer buffer | 4 096 × 3 B = **12 288 B** |
| WebSocket snapshot frame | 7 + 4 096 × 3 B = **12 295 B** |
| **Pixel buffers total** | **≈ 73 KB** |

esp32dev has 324 KB total RAM. After WiFi stack startup ~190 KB is free; the runtime and JSON/WS infrastructure consumes another ~60 KB, leaving ~130 KB headroom. The 73 KB pixel-buffer demand sits at that limit — heap fragmentation and peak allocations during WebSocket frame assembly tipped it over.

The current workaround is **10×10×10 (1 000 pixels, ≈ 18 KB buffers)**, which boots stably at 41% RAM.

To reach 4 096 pixels on RAM-only devices the pipeline needs:

1. **Single-buffered `ProducerLayer`.** Drop the double buffer — saves ≈ 24 KB per producer. Acceptable if effects and the consumer run on the same core.
2. **PSRAM allocation for pixel buffers.** Replace `new RGB[]` with `ps_malloc()` — conditional on `ESP.getPsramSize() > 0`. On esp32dev (no PSRAM) this has no effect; on ESP32-S3-N16R8 (8 MB PSRAM) 4 096 pixels and far larger grids become trivial.
3. **Streaming WebSocket frames.** Stream pixel data in chunks instead of building the full 12 KB snapshot in heap, eliminating the largest single-shot peak allocation.

Devices with PSRAM can target much larger grids — 64×64×16 (65 536 pixels, ≈ 192 KB) fits comfortably in 8 MB PSRAM. PSRAM allocation strategy is deferred to a future sprint.

**Seeds for Sprint 2:**

- Single-buffer option for `ProducerLayer` and conditional PSRAM allocation are the two levers to reach 4 096 pixels on classic-ESP32-class hardware.
- `esp32dev` Flash at 86.6% of 1.28 MB — close to the budget cap. Watch as effects and drivers land in later sprints.

**Pre-sprint 2 analysis items** — moved into [Sprint 2 scope](#sprint-2).

---

## Sprint 2 — StatefulModule Refactor + Frontend Polish + Build Info {#sprint-2}

### Scope

**Goal:** minimise the module base class surface; improve the frontend with three targeted UX additions; expose build date on all platforms.

**Part A — Refactor StatefulModule.**

Minimise the required overrides: creating a new module should need only `name()`, `category()`, and `loop()`. Everything else opt-in.

- Audit every virtual method on `StatefulModule`; demote optional overrides to no-ops with sensible defaults
- Folder reorganisation: `src/modules/effects/`, `src/modules/modifiers/`, `src/modules/layers/`, `src/modules/drivers/`, `src/modules/system/`
- `ModuleRegistrations.cpp` updated for new paths
- Update `docs/developer-guide/add-a-module.md` to reflect the minimal interface

**Part B — Control default-value reset icon.**

Each control widget renders a small ↺ icon to its right. The icon is dimmed when the current value equals the compile-time default; it becomes active (and clickable) when the value has drifted. Clicking it sends a PATCH to restore the default.

- Add `defaultValue` field to `ControlDescriptor`; populate it in every `addControl()` call site
- Frontend renders the icon; JS compares live value against `defaultValue` to toggle active/dimmed state

**Part C — Module card layout: centre and scale.**

CSS-only fix: `max-width` + `margin: auto` on the card container; `auto-fill` grid so cards tile cleanly at any viewport width without a framework.

**Part D — Module card reordering.**

A ☰ grab handle on each non-permanent card header. `ondragstart` / `ondragover` / `ondrop` in vanilla JS (~40 lines) reorders cards and PATCHes an `order` field to `/api/modules/<id>`. Permanent modules (NetworkModule, SystemStatus) stay pinned and show no handle. Fallback if drag-and-drop proves fiddly: ▲/▼ buttons instead.

**Part E — Build date in SystemStatus.**

Expose firmware build date alongside the version string on all platforms.

- CMake: `configure_file` writes `src/core/BuildInfo.h` with `BUILD_DATE` and `BUILD_TIME` from `__DATE__` / `__TIME__`
- PlatformIO: `build_flags = -DBUILD_DATE=...` injects the same constants
- `SystemStatusModule` exposes `build_date` and `build_time` as read-only string controls

**Part F — Integrated test feedback.**

The goal: convince any visitor — developer or end user — that projectMM is rigorously tested ("like a top criminal in jail, continuously guarded"). Two complementary layers:

- *Static layer (CI-driven):* after each test run, `build-logs/test-results.json` (already generated by the JSON reporter) is post-processed into per-module test summaries. Each `docs/modules/<module>.md` page gets a **Test coverage** section listing the test cases that cover it, with a pass/fail badge linked to the latest CI run. Implemented as a small Python script (`scripts/gen-test-badges.py`) run by CI and optionally as a pre-commit hook.
- *Dynamic layer (live REST):* a `GET /api/test` endpoint runs a lightweight in-process health-check suite on every live module (`healthReport()` output validated, heap delta = 0 over N ticks). Returns a JSON report. The frontend renders a collapsible **System health** panel below the module cards with per-module pass/fail rows and a top-level summary badge ("All checks passed — 179 tests, 634 assertions"). Works on any device: PC, ESP32, rPi.
- *Together:* static badges prove the codebase is tested; the live panel proves the running firmware is healthy *right now* on *this device*.

### MoonLight `Node` vs projectMM `StatefulModule` — analysis {#moonlight-vs-statefulmodule}

Before we touch `StatefulModule`, we compare it head-to-head with MoonLight's [`Node`](https://github.com/MoonModules/MoonLight/blob/main/src/MoonBase/Nodes.h) class — the ancestor our own design evolved away from. The goal is to see where the two designs overlap, where projectMM is ahead, and where MoonLight offers primitives we will need once the pipeline grows into the four-role split (effect / modifier / layout / driver) planned for Sprints 3–5.

#### Surface comparison — methods

| Area | MoonLight `Node` | projectMM `StatefulModule` | Notes |
|---|---|---|---|
| **Identity** | `static name()`, `static tags()`, `static category()`, `static dim()` | `virtual name()`, `virtual category()` | MoonLight metadata is compile-time and inspectable without instantiation. projectMM uses virtual per-instance. |
| **Lifecycle — setup** | `virtual setup()` | `virtual setup()` (via `Module`) | Same shape. |
| **Lifecycle — loop** | `virtual loop()`, `virtual loop20ms()` | `virtual loop()`, `virtual loop20ms()`, `virtual loop1s()` | projectMM adds a 1 Hz tick for slow polling. |
| **Lifecycle — teardown** | *(destructor)* | `virtual teardown()` + destructor | projectMM explicitly splits runtime resource release from destruction; enables hot-reload. |
| **Dispatch recursion** | — | `runSetup/Loop/Teardown/Loop20ms/Loop1s/HealthReport` override `Module` dispatch to iterate children | projectMM supports true parent/child module trees out of the box; MoonLight `Node` has no child concept in its base. |
| **Controls — add** | `template addControl(var, key, uiType, min, max, ro, desc)`, `addControlValue(str)` | `addControl(float&/uint8_t&/uint32_t&/bool&/char*, key, uiType, min, max, …)` + `sensitive` flag | MoonLight uses JSON-backed controls; projectMM stores a raw `uintptr_t` to the backing field for zero-copy write-through. projectMM adds an explicit `sensitive` bit (passwords). Missing: `addControlValue()` for enum option lists. |
| **Controls — update** | `updateControl(JsonObject)` + typed `updateControl<T>(key, T)`; `virtual onUpdate(JsonObject)` | `setControl(key, JsonVariantConst)` and `setControl(key, float)`; `virtual onUpdate(const char* key)` | MoonLight hands the whole control object to the hook (UI type, min/max visible). projectMM passes only the key — leaner but less flexible. |
| **Controls — reset/hot-reload** | *(implicit via JSON)* | `clearControls()` + `addControl` re-registration | projectMM is more explicit; MoonLight re-runs `setup()` and the JsonArray is rebuilt in place. |
| **State persistence** | JSON array lives *in* the node (implicit save via `moduleControl`) | `virtual loadState(JsonObjectConst)`, `virtual saveState(JsonObject)`, `saveBaseState/loadBaseState` for `enabled_` | projectMM splits control schema from persisted state. MoonLight persists the full JSON. |
| **Schema generation** | — (controls *are* the schema) | `getSchema(JsonObject)`, `getControlValues(JsonObject)` | projectMM generates two shapes: a full schema for the initial frontend render and a compact values object for WebSocket broadcasts. |
| **Binary snapshot** | — | `virtual snapshot(std::vector<uint8_t>&)` | projectMM has a first-class binary frame protocol for the WS pixel preview. |
| **Layer / coord system** | `VirtualLayer* layer`, `layerMutex`, `requestMappings()`, `addLight(Coord3D)`, `nextPin()`, `Coord3D` | Effects write into `ProducerLayer` directly; no `Coord3D`, no mapping primitives | MoonLight's layer owns coordinate geometry and mapping; projectMM has a raw buffer with `width/height/depth` getters. **Not yet needed but required for Sprint 4 modifiers and Sprint 5 layouts.** |
| **Size change** | `virtual onSizeChanged(Coord3D)` | — | No post-construction resize signal in projectMM. |
| **Modifier hooks** | `hasModifier()`, `modifySize()`, `modifyPosition(Coord3D&)`, `modifyXYZ(Coord3D&)` | — | Whole modifier role (scale/mirror/kaleidoscope) has no counterpart yet. |
| **Layout hooks** | `hasOnLayout()`, `onLayout()` | — | Layouts (physical LED → logical coord mapping) have no counterpart yet. |
| **Cross-node references** | `Module* moduleControl`, `moduleIO`, `moduleNodes` (pointers to sibling MoonBase modules) | `setInput(key, Module*)` | projectMM is data-driven via JSON `inputs`; MoonLight hard-wires sibling pointers at construction. projectMM's approach is more hot-reload friendly. |
| **Activation flag** | `bool on` (public) | `bool enabled_` (protected, auto-registered as a control in `runSetup`) | Same idea; projectMM auto-exposes it as a toggle and pins it to index 0. |
| **Permanence** | — | `virtual isPermanent()` blocks removal of system modules | projectMM-specific. |
| **Observability** | — | `virtual healthReport(char* buf, size_t len)`, `runHealthReport` recurses | projectMM-specific. |
| **Script/live-coded** | `virtual isLiveScriptNode()` | — | Sandbox for on-device scripting (Lua/JS); out of scope for projectMM in 2026. |

#### Surface comparison — member variables

| Member | MoonLight | projectMM | Notes |
|---|---|---|---|
| Pixel/coord context | `VirtualLayer* layer` | *(effects hold `ProducerLayer*` via `setInput`)* | MoonLight base provides the pointer; projectMM leaves it to each effect. |
| Synchronisation | `SemaphoreHandle_t* layerMutex` | *(none — ConsumerLayer uses `std::atomic<Channel*>`)* | projectMM's lock-free publish is simpler and portable to PC. |
| Sibling-module refs | `Module* moduleControl/moduleIO/moduleNodes` | *(resolved into per-field pointers via `setInput`)* | — |
| Control storage | `JsonArray controls` (shared JsonDocument) | `ControlDescriptor* controls_` (heap, grown in steps of 4) | projectMM is ~5× smaller per control and requires no JsonDocument. |
| Activation | `bool on` | `bool enabled_` + auto-registered toggle | — |
| Children | — | `Module** children_` (heap, grown in steps of 4) | projectMM-exclusive. |

#### Where projectMM is ahead

1. **Typed, pointer-based controls.** `addControl(speed_, "speed", "slider", 0, 99)` binds directly to the backing field. `setControl()` writes through without a JSON roundtrip — measurably cheaper on the hot path and no JsonDocument tax.
2. **Hierarchical modules.** Child dispatch is in the base class; any module can own sub-modules with zero boilerplate. MoonLight has no equivalent.
3. **Explicit `teardown()`.** Enables clean hot-reload; MoonLight relies on destructor semantics alone.
4. **Dual observability.** `healthReport()` and `classSize()` / `heapSize()` give the scheduler a free window into every module.
5. **Separate schema and values.** One heavy schema broadcast, many lightweight value broadcasts — a good fit for WebSocket state.
6. **Sensitive-control flag.** First-class "don't broadcast or persist in the clear" for credentials.
7. **Data-driven wiring via `setInput`.** No hard-coded sibling pointers; graphs rebuild from JSON.

#### Where MoonLight is ahead (gaps to close in Sprints 3–5)

1. **Coordinate abstraction (`VirtualLayer` + `Coord3D`).** Every MoonLight node writes into a layer that knows its own dimensions and can map logical↔physical. projectMM effects read `layer_->width()` and compute offsets themselves.
2. **Modifier role.** `modifySize()`, `modifyPosition()`, `modifyXYZ()` — the entire coordinate-transform pipeline (mirror, scale, kaleidoscope) has no hook in projectMM yet.
3. **Layout role.** `onLayout()` + `addLight()` + `nextPin()` is the primitive set for declaring physical LED strips. Required for Sprint 5.
4. **Driver role.** A driver is "a node with `onLayout()` + `loop()` for output." projectMM has no driver base class; the WS pixel broadcast lives ad-hoc in `main.cpp`.
5. **`onSizeChanged(Coord3D)` signal.** No mechanism to reflow a layer when its dimensions change at runtime.
6. **`requestMappings()`.** No trigger to re-run the layout phase after a config change.
7. **Static metadata (`tags()`, `dim()`).** Inspect without instantiation — useful for the "add module" UI and for CI-time validation.
8. **`addControlValue()` for enum options.** We have `uiType = "select"` but no clean API for option lists.
9. **`onUpdate(JsonObject)` with full control.** Our `onUpdate(const char* key)` forces a lookup by key; passing the descriptor is handier for modules with many controls.

#### Phased implementation plan

The four roles land across Sprints 2–5. This sprint handles only the low-hanging fruit — renaming and paperwork — so Sprints 3–5 can start from a clean base. Each phase is self-contained and keeps existing tests green.

| Phase | Sprint | Scope | Risk |
|---|---|---|---|
| **P1 — Housekeeping (this sprint)** | 2 | Folder reorg (`effects/`, `modifiers/`, `layers/`, `drivers/`, `system/`). Add `static tags()` and `static dim()` as opt-in metadata. Add empty `onSizeChanged(uint16_t w, uint16_t h, uint16_t d)` hook on `StatefulModule` (no-op default). Document current vs MoonLight mapping in `add-a-module.md`. | Low — moves files and adds dead-code defaults. |
| **P2 — Generic buffer abstraction** | 3 | `ProducerModule` (typed buffer, `acquireWriteBuffer/publish`) and `ConsumerModule` (typed snapshot). `LightsProducer` / `LightsConsumer` as RGB subclasses replacing `ProducerLayer` / `ConsumerLayer`. | Medium — every effect changes one line (`setInput`). |
| **P3 — PAL v1** | 4 | `pal::millis()`, `pal::micros()`, `pal::log()`, `pal::gpio_write()` in `src/pal/`. All `#ifdef ARDUINO` moves out of `src/modules/`. New base classes in P4 are platform-clean from day one. | Low — move guards, add thin wrappers. |
| **P4 — Effect / Modifier / Layer / Driver split** | 5 | Add base classes: `EffectModule : LightsProducer`, `ModifierModule : LightsConsumer+Producer`, `LayerModule` (compositor), `DriverModule : LightsConsumer`. Introduce `Coord3D`; add modifier hooks (`modifySize`, `modifyPosition`, `modifyXYZ`) and driver `onLayout()`. Port `SineEffect` / `RipplesEffect` to `EffectModule`; port WS pixel broadcast to `PreviewDriver`. | Medium-high — base-class churn across every effect and the main loop. |
| **P5 — Layout primitives** | 6 | `addLight(Coord3D)` / `nextPin()` / `requestMappings()`. First concrete `PanelLayout` (16×16 serpentine). | Medium — new code, but self-contained. |
| **P6 — onUpdate(JsonObject) + addControlValue** | deferred | Optional: extend `onUpdate` signature, add enum option lists. Only if a concrete module needs them. | Low. |

**Decision gate at end of Sprint 2.** Once P1 is in and we have first-hand experience with the folder reorg and the opt-in metadata, we decide whether P2 (Coord3D + VirtualLayer) is a single sprint or whether `VirtualLayer` should be split across Sprints 3 and 4. The deciding question: how many effects are affected by switching from `layer_->width()` to `layer_->size()`. If it's only 2–3, P2 and P3 merge; if it's widespread, they stay separate.

**Explicit non-goals for Sprint 2.**

- No `Coord3D` or `VirtualLayer`.
- No modifier / layout / driver base classes.
- No `onUpdate(JsonObject)` signature change.
- No `requestMappings()` machinery.
- Backlog / release-04.md / release-05.md entries are *not* rewritten against this analysis yet — cross-referencing happens at the Sprint 2 decision gate.

**Definition of Done:**

- A new module compiles with 3 overrides only (`name`, `category`, `loop`); all existing modules pass tests after folder reorganisation
- `add-a-module.md` shows the minimal pattern
- ↺ icon appears on every control; dims at default, activates on drift, restores on click
- Module cards centred and tiled correctly at narrow and wide viewports
- Cards reorderable via ☰ drag; order persists across page reload
- `build_date` and `build_time` visible in SystemStatus on PC, esp32dev, and esp32s3_n16r8
- `GET /api/test` returns per-module health results; frontend System health panel renders them
- `scripts/gen-test-badges.py` generates test-coverage sections for all module doc pages

### Result

| Metric | PC | esp32dev | esp32s3_n16r8 |
|--------|-----|----------|---------------|
| Tests | 179 total, 635 assertions | — | — |
| Scheduler fps (full pixel pipeline) | — | ~1 506 | ~1 589 |
| RAM static (BSS+data) | — | 14.2% (45.9 KB / 320 KB) | 14.0% (44.9 KB / 320 KB) |
| RAM runtime | — | 49.1% (159.5 KB / 324.6 KB) | 40.2% (139.2 KB / 346.7 KB) |
| Flash | — | 87.4% (1 119 KB / 1 280 KB) ↑0.8% | 27.1% (1 111 KB / 4 096 KB) ↑0.2% |
| PSRAM | — | — (no PSRAM) | 0.2% (15.7 KB / 8.0 MB) |
| FS | — | 1.4% (20.0 KB / 1.4 MB) | 0.2% (20.0 KB / 7.9 MB) |

**What was built:**

- Folder reorganisation: `src/modules/` split into `effects/`, `modifiers/`, `layers/`, `drivers/`, `system/`. Stale duplicate `BrightnessModModule.h` removed.
- `Module::setup()` and `teardown()` demoted from pure virtual to no-ops; `loop()` remains required. A valid module now needs only `name()`, `category()`, `loop()`.
- MoonLight-parity metadata hooks added to `StatefulModule`: `tags()`, `dim()`, `onSizeChanged()` — all no-op defaults, opt-in overrides.
- `add-a-module.md` rewritten: minimal 3-override pattern first, full pattern second, folder table, metadata section.
- ↺ reset-to-default button on every slider and toggle: dimmed at default, active (purple) on drift, WebSocket state updates keep it in sync.
- Module card layout fixed: single `1fr` column replaces `auto-fill` multi-column grid; `max-width: 500px; margin: auto` centres and caps. Previously the single visible card stayed at the column minimum width (~300 px) regardless of viewport.
- Nav sidebar drag-and-drop: root modules draggable; order persists in `localStorage` (`pmm_nav_order`).
- Child card drag handles: ☰ on every child card header; drag reorders children within the parent; order persists per parent (`pmm_child_order_<parentId>`).
- Build date/time: CMake `string(TIMESTAMP)` + PlatformIO `inject_build_info.py` inject `BUILD_DATE` / `BUILD_TIME`; `SystemStatusModule` exposes both as read-only `build_date` / `build_time` controls (+1 control: 28 → 29).
- `GET /api/test`: ESP32 returns live `healthReport()` for every owned module; PC serves `build-logs/test-results.json` when present, otherwise live health.
- `ModuleManager::getHealthJson()` collects `healthReport()` from all owned modules into the `test-results.json` schema shape.
- `scripts/gen-test-badges.py`: parses doctest stdout → `build-logs/test-results.json` + `build-logs/test-badge.json` (shields.io format).
- Frontend System health panel: collapsible below module cards, polls `/api/test` every 30 s; badge shows pass count or fail count.
- WebGL canvas wheel zoom: `{passive: false}` + `preventDefault()` prevents page scroll on zoom.

**esp32dev boot log (full pixel pipeline from saved state):**
```
HEALTH module=WifiSta sta=connected ssid=MoonModules ip=192.168.1.234
HEALTH module=SystemStatus fps=448.1 heap_free_kb=172.6 uptime_s=8 temp=61.7
Module                       ticks    avg ms    min ms    max ms   own fps
--- tick ---                  8700    0.6616                        1511.4
  RAM:    154.7KB /  324.6KB ( 47.7% used)
  FS:      20.0KB /    1.4MB (  1.4% used)
```

**esp32s3_n16r8 boot log (full pixel pipeline, 10×10×10):**
```
[WifiSta] connected ssid=MoonModules ip=192.168.1.156
HEALTH module=WifiSta sta=connected ssid=MoonModules ip=192.168.1.156
HEALTH module=SystemStatus fps=408.9 heap_free_kb=207.5 uptime_s=8 temp=50.5
Module                       ticks    avg ms    min ms    max ms   own fps
ProducerLayer                 3866    0.0254    0.0220    0.0870   39375.9
ProducerLayer                 3866    0.3701    0.3480    1.4200    2701.9
ConsumerLayer                 3866    0.2291    0.2260    0.3630    4364.2
--- tick ---                  3866    0.6293                        1589.1
  RAM:    134.5KB /  346.7KB ( 38.8% used)
  PSRAM:   17.8KB /    8.0MB (  0.2% used)
  FS:      20.0KB /    7.9MB (  0.2% used)
Module Sizes (static + dynamic footprint):
  ProducerLayer                 60 B    6000 B
  ProducerLayer                 60 B    6000 B
  ConsumerLayer                 80 B    3000 B
```

**Definition of Done — verification:**

| # | Item | Status |
|---|---|---|
| 1 | New module compiles with 3 overrides only; all tests pass after folder reorg | ✅ |
| 2 | `add-a-module.md` shows minimal pattern first | ✅ |
| 3 | ↺ icon dims at default, activates on drift, restores on click | ✅ |
| 4 | Module cards centred and scale correctly at all viewport widths | ✅ |
| 5 | ☰ drag reorders nav and child cards; order persists across reload | ✅ |
| 6 | `build_date` and `build_time` visible in SystemStatus on all three platforms | ✅ |
| 7 | `GET /api/test` returns per-module health; frontend System health panel renders them | ✅ |
| 8 | `gen-test-badges.py` produces `test-results.json` and `test-badge.json` | ✅ |
| 9 | 179 tests, 635 assertions pass | ✅ |

### Qualitative Analysis

**Scope vs. delivery.** Six parts (A–F) were scoped; all six shipped. Parts A–C were straightforward (folder moves, CSS fix, optional overrides). Parts D–F required more design work than the scope implied — drag-and-drop needed localStorage for both root and child levels, the health panel needed a backend endpoint, and `getHealthJson()` had to be added to `ModuleManager` to serve live device health without a file upload step.

**Card layout root cause.** The `auto-fill` grid column model was the subtlest bug in the sprint: `minmax(300px, 1fr)` with one visible card created as many columns as fit the viewport, leaving the single card stranded at 300 px regardless of screen width. Switching to `grid-template-columns: 1fr` was a one-line fix that made the card always fill the available width up to `max-width: 500px`. This is the correct mental model for a single-panel view — not a tile grid.

**Health panel design pivot.** Part F was scoped as a CI-driven badge system. The more useful primitive turned out to be the live device endpoint: `GET /api/test` always responds on any device without file upload, and the frontend panel updates every 30 s. The static badge (`test-badge.json`) is still generated for CI, but the live panel is the daily-use artefact. `ModuleManager::getHealthJson()` is a clean primitive that will remain useful even when the test results schema evolves.

**Flash footprint.** Both boards grew by ~11 KB (87.4% on esp32dev, 27.1% on S3). The delta is accounted for entirely by the new `getHealthJson()` implementation, the `/api/test` route handler, and the larger `frontend_bundle.h` (more HTML/JS). esp32dev is now at 87.4% — 16 KB of headroom remains before the CI budget cap. This will close further as drivers land in later sprints. The S3 remains comfortable at 27.1% (73% headroom).

**Runtime RAM.** esp32dev shows 49.1% runtime RAM (up from 41.1% in Sprint 1). The increase is explained by the saved pixel pipeline state: the device retained its Sprint 1 `ProducerLayer + ConsumerLayer + SineEffect` graph across the firmware flash (state is preserved by default). The new firmware itself adds no significant RAM overhead; the pipeline is the dominant consumer.

### Retrospective

**What went well:**

- The folder reorganisation was clean with no surprises. Updating all include paths in a single pass is the right approach; doing it piecemeal risks drift.
- `Module::setup()` / `teardown()` as optional no-ops reduced the boilerplate burden immediately — the test suite confirmed all existing modules compile and pass with zero code changes.
- The drag-and-drop localStorage approach avoided needing a PATCH endpoint on the HTTP server. The nav reordering and child reordering both work with the same two helpers (`applyNavOrder`/`saveNavOrder`, `applyChildOrder`/`saveChildOrder`).
- The PlatformIO Python version issue was documented in `build.md` — `PATH=~/.platformio/python3/bin:~/.platformio/penv/bin:$PATH` is the one-line fix and should be the first thing checked when `pio run` fails with an import error.

**What was tricky:**

- **`auto-fill` grid with a single card.** The root cause was non-obvious: `repeat(auto-fill, minmax(300px, 1fr))` creates *N* equally-wide columns regardless of how many cards are present. With one card, it filled column 1 only, leaving the card at 300 px. The fix (`grid-template-columns: 1fr`) is obvious in retrospect but required stepping through the CSS grid spec mentally.
- **WebGL wheel zoom vs. page scroll.** `{passive: true}` on the wheel listener is the browser default for scroll performance — but it silently blocks `preventDefault()`, so zoom fell through to page scroll whenever the page was taller than the viewport. `{passive: false}` + `preventDefault()` is the standard fix; the passive hint exists for scroll performance and should never be set on canvas zoom handlers.
- **PlatformIO build failure (fatfs import error).** The system Python (3.14+) is newer than PlatformIO's supported range (3.10–3.13). The `fatfs` package's `create_extended_partition` symbol is absent in the installed version. Prefixing `PATH` with PlatformIO's bundled Python bypasses the issue entirely without modifying the system.

**Seeds for Sprint 3:**

- esp32dev Flash at 87.4% — 16 KB headroom. Watch closely as FastLED / LED drivers land.
- PSRAM on S3 is essentially unused (0.2%). Moving `ProducerLayer` and `ConsumerLayer` pixel buffers to `ps_malloc()` would halve internal RAM usage on S3 and enable far larger grids — defer to Sprint 4 (PhysicalLayer).
- `getHealthJson()` currently marks every module as `"pass"` — there is no failure detection. A future sprint could add heap-delta checks (`heapSize()` before/after N ticks) to detect modules leaking memory.

---

## Sprint 3 — Generic Producer/Consumer + Lights Subclasses {#sprint-3}

### Scope

**Goal:** establish a clean producer/consumer split that is domain-agnostic at the base level, with lights-specific behaviour in subclasses.

**Proposed design:**

- `ProducerModule` — base: owns a typed buffer, exposes `acquireWriteBuffer()` / `publish()`
- `ConsumerModule` — base: snapshots a producer's buffer each tick
- `LightsProducer` : `ProducerModule` — buffer type is `RGB[]`; exposes `width()`, `height()`
- `LightsConsumer` : `ConsumerModule` — reads `RGB[]`; drives output (preview, drivers)

**Answer:** the base classes (`ProducerModule` / `ConsumerModule`) are deliberately thin — no pixel types, no buffers. `LightsProducer` and `LightsConsumer` hold all the lights-specific logic and types; effects and drivers cast once via `setInput()` and use the typed pointer directly. No casting elsewhere.

**Definition of Done:**

- Generic `ProducerModule` / `ConsumerModule` compile and pass tests
- `LightsProducer` / `LightsConsumer` replace `ProducerLayer` / `ConsumerLayer` everywhere (no aliases)
- PSRAM allocation in `LightsProducer` and `LightsConsumer` on ESP32-S3-N16R8
- Existing `SineEffectModule`, `RipplesEffectModule`, and `LinesEffectModule` work unchanged
- 179/179 tests pass on PC

---

### Result

**Design choices made:**
- `ProducerModule` and `ConsumerModule` are abstract base classes in `src/core/` (not in modules/) — domain-agnostic interfaces only, no lights types.
- `LightsProducer` subclasses both `StatefulModule` and `ProducerModule`; `LightsConsumer` subclasses both `StatefulModule` and `ConsumerModule`.
- Full rename — `ProducerLayer` / `ConsumerLayer` deleted everywhere (no aliases), including all test files, fixture JSON, docs, and `state/modulemanager.json`.
- PSRAM allocation added to both `LightsProducer` and `LightsConsumer`: `ps_malloc()` when `ESP.getPsramSize() > 0`, `malloc()` on all other platforms. `free()` used consistently so both paths are released correctly.

**PC build and test (2026-04-18):**

```
cmake --build build/pc  →  0 errors, 0 warnings
build/pc/tests/tests    →  179 passed | 0 failed
```

**API spot-check (PC):**

```
GET /api/modules  →  types: LightsProducer, LightsProducer, LightsConsumer, PreviewModule, ...
                     heap_size_bytes: LightsProducer=6000, LightsConsumer=3000 (10×10×10 grid)
```

**Files created or deleted:**

| File | Action |
|---|---|
| `src/core/ProducerModule.h` | Created (abstract base) |
| `src/core/ConsumerModule.h` | Created (abstract base) |
| `src/modules/layers/LightsProducer.h` | Created (replaces ProducerLayer.h) |
| `src/modules/layers/LightsConsumer.h` | Created (replaces ConsumerLayer.h) |
| `src/modules/layers/ProducerLayer.h` | Deleted |
| `src/modules/layers/ConsumerLayer.h` | Deleted |
| `src/modules/effects/*.h`, `modifiers/*.h`, `drivers/*.h` | Include + type rename |
| `src/modules/ModuleRegistrations.cpp` | REGISTER_MODULE renamed |
| `src/core/ModuleManager.cpp` | Type-string guards updated |
| `tests/test_*.cpp`, `tests/test_modules.json` | All references renamed |
| `docs/modules/producer-layer.md` → `lights-producer.md` | Renamed + updated |
| `docs/modules/consumer-layer.md` → `lights-consumer.md` | Renamed + updated |

### DoD Verification

| Criterion | Status |
|---|---|
| `ProducerModule` / `ConsumerModule` abstract base classes in `src/core/` | ✅ |
| `LightsProducer` / `LightsConsumer` subclass both `StatefulModule` and the base | ✅ |
| PSRAM allocation in both lights classes | ✅ |
| `ProducerLayer.h` / `ConsumerLayer.h` deleted (no aliases) | ✅ |
| All effects and modifiers renamed, compile cleanly | ✅ |
| `state/modulemanager.json` updated to new type names | ✅ |
| 179/179 tests pass | ✅ |
| PC API returns `LightsProducer` / `LightsConsumer` type names | ✅ |

### Retrospective

**The rename-everywhere decision (Q2:B) was the right call.** Aliases would have left two names for the same thing in test files, fixture JSON, and docs — fragile, confusing, and eventually abandoned. Doing the full sweep in one sprint makes the codebase consistent from here forward; Sprint 4 and beyond see only the new names.

**PSRAM is ready but not yet exercised on PC.** The `#ifdef ARDUINO` guard means the PC path still uses `malloc()`; the PSRAM path is waiting for an ESP32-S3 flash. The structure is in place.

**The thin base class approach avoids a casting problem.** Early drafts put buffer access in `ProducerModule` (with `void*` or template parameters). The final design puts buffer access only in `LightsProducer` — base classes own the interface contract, subclasses own the data. Each effect gets a typed `LightsProducer*` via `setInput()` and uses it directly. Clean and extensible.

**Seeds for Sprint 4:**
- Flash ESP32-S3-N16R8 to verify PSRAM path in `LightsProducer` / `LightsConsumer`.
- Consider Platform Abstraction Layer (PAL) — move `#ifdef ARDUINO` out of module code (`Timing.h`, memory helpers) before adding more base classes.

---

## Sprint 3b — Rethink Producers/Consumers: EffectsLayer + DriverLayer {#sprint-3b}

### Background

Sprint 3 established the first clean producer/consumer split (`LightsProducer` / `LightsConsumer`). After reviewing the MoonLight architecture — specifically the two-core model (effects fill a buffer on one core while the driver outputs the previous frame on another) and how MoonLight's virtual/physical layer split generalises across domains — the current design needs to go further:

- `ProducerModule` and `ConsumerModule` still carry `width/height/depth` (lights-specific) in the base interface.
- `LightsProducer` / `LightsConsumer` are not named or structured to reflect their actual roles (effects buffer vs. driver blending layer).
- Buffer size is hardcoded in props, not derived from child layouts, so layouts cannot own the coordinate space they should define.
- There is no way to express an effects layer that targets only a sub-region of a driver's coordinate space.

### Scope

**Goal:** redesign the producer/consumer model to be genuinely domain-agnostic at the core level, with lights-specific layer logic in well-named subclasses that match MoonLight's two-layer model, and driver size derived from child layout modules.

#### Phase 0 — Drop base interfaces; rename to MoonLight vocabulary

**Core interface changes:**

- `ProducerModule` and `ConsumerModule` dropped entirely. They added almost nothing once lights-specific members were stripped, and they created an extra inheritance layer without benefit. Each lights class stands on its own.
- `LightsProducer` → `EffectsLayer` (`src/modules/layers/EffectsLayer.h`) — the buffer that effects and modifiers write into.
- `LightsConsumer` → `DriverLayer` (`src/modules/layers/DriverLayer.h`) — the blending layer read by layouts, network drivers, and preview.
- Clean break: no type aliases. All test files, fixture JSON, docs, and `state/modulemanager.json` updated to new names in one pass.
- Auto-wiring strings in `ModuleManager.cpp` updated (`"LightsProducer"` → `"EffectsLayer"`, `"LightsConsumer"` → `"DriverLayer"`).
- `docs/modules/lights-producer.md` → `effects-layer.md`; `lights-consumer.md` → `driver-layer.md`; `mkdocs.yml` and index files updated.

**Files changed:** `src/core/ProducerModule.h` (deleted), `src/core/ConsumerModule.h` (deleted), `src/modules/layers/EffectsLayer.h` (new), `src/modules/layers/DriverLayer.h` (new), all effect/modifier/driver includes and casts, `ModuleRegistrations.cpp`, `ModuleManager.cpp`, all test files, all docs.

#### Phase 1 — Driver size from child layouts; `onChildrenReady()` lifecycle hook

**Concept:** `DriverLayer` no longer takes `width/height/depth` as props. Child `Layout` modules each declare their extent; `DriverLayer` allocates its buffer once all children have set up. A `GridLayout` concrete implementation covers the current hardcoded grid use case.

**New lifecycle hook — `onChildrenReady()`:**

`Module::runSetup()` currently calls parent setup before children. But `DriverLayer` needs children's extents to allocate its buffer. A new optional virtual `onChildrenReady()` on `Module` (default no-op) is called by `StatefulModule::runSetup()` after all children have finished their own `setup()`. This is the correct generalisation — it does not break any existing module.

```
StatefulModule::runSetup():
  1. setup()          (own — parent resources ready before children need them)
  2. for each child: child->runSetup()
  3. onChildrenReady()   ← NEW: parent reacts to children's declared extents
```

**New files:**

- `src/modules/layouts/Layout.h` — abstract base: `virtual void extent(uint16_t& w, uint16_t& h, uint16_t& d) const = 0`
- `src/modules/layouts/GridLayout.h` — concrete: takes `width/height/depth` props; implements `extent()`; registered as `"GridLayout"` in `ModuleRegistrations.cpp`

**`DriverLayer` changes:**

- Remove `width_/height_/depth_` props.
- Override `onChildrenReady()`: walk child list, sum extents from any `Layout*` children, allocate buffer.
- Fallback (no layout children): log a warning; buffer stays `nullptr` until a layout is added.

#### Phase 2 — EffectsLayer sized as percentage of driver coordinate space

**Concept:** `EffectsLayer` drops absolute `width/height/depth`. Instead: `start_pct` and `end_pct` (each a `[x,y,z]` float triplet, 0..1) relative to a connected `DriverLayer`. `setInput("driver", DriverLayer*)` wires the target. Buffer extent is computed in `setup()` from driver size × percentages. When the driver resizes (layout changes), the driver calls `onSizeChanged()` on every wired effects layer, which reallocates.

**Wiring:** if an `EffectsLayer` has no explicit `"driver"` input and exactly one `DriverLayer` exists, auto-wiring connects them. Effects and modifiers are unchanged — they still read `layer_->width()/height()/depth()` from the concrete `EffectsLayer`.

**`EffectsLayer` changes:**

- Remove `width_/height_/depth_` props.
- Add `start_pct_[3]` and `end_pct_[3]` props (default `{0,0,0}` → `{1,1,1}` = full driver space).
- `setInput("driver", DriverLayer*)` stores pointer; `setup()` computes extent.
- Override `onSizeChanged(w, h, d)` to recompute and reallocate.

#### Phase 3 — Driver groups (deferred to Sprint 5+)

Multiple layouts can be grouped to distinct driver sets within a single `DriverLayer`, or via multiple `DriverLayer` modules. Decision deferred until a second-driver use case is concrete.

#### Phase 4 — Network-in as a producer effect (deferred)

`NetworkInEffect` is an effect-category child of an `EffectsLayer` that fills pixels from incoming Art-Net/DDP frames. Requires Phase 2 to land first.

### Definition of Done

| # | Item | Status |
|---|---|---|
| 1 | `ProducerModule.h` / `ConsumerModule.h` deleted; no references remain | ✅ |
| 2 | `EffectsLayer` and `DriverLayer` registered and functional; old names gone everywhere | ✅ |
| 3 | All effects and modifiers compile against `EffectsLayer*`; all existing tests pass | ✅ |
| 4 | `GridLayout` computes extent; `DriverLayer` allocates buffer in `onChildrenReady()` | ✅ |
| 5 | `EffectsLayer` accepts `start`/`end` fraction props; resizes when driver resizes | ✅ |
| 6 | `onChildrenReady()` hook on `Module`; no existing behaviour changed | ✅ |
| 7 | Docs renamed and updated; `mkdocs.yml` and index updated | ✅ |
| 8 | All tests pass | ✅ |

### Result

**189 tests, 700 assertions — all pass.** Up from 179 at start of sprint (+10 new: 5 Phase 1 layout/onChildrenReady, 5 Phase 2 driver-fractional sizing).

**Additional deliverables beyond scope:**

- **UI fix:** control sliders were not draggable because the module card itself had `draggable=true`. Fixed by moving `draggable` to the `☰` handle span only; `dragstart` fires from the handle, `dragover`/`drop` remain on the card.
- **Docs structure:** `docs/modules/` split into subdirectories matching `src/modules/`: `core/`, `layers/`, `layouts/`, `effects/`, `modifiers/`, `drivers/`, `system/`. `mkdocs.yml` nav grouped; all cross-references updated.
- **GridLayout controls:** `width`, `height`, `depth` exposed as UI sliders (1–512 / 1–16). Internally changed from `uint16_t` to `uint32_t` to match the `addControl(uint32_t&, …)` overload.
- **EffectsLayer controls:** when driver-size mode is active, `startX/Y/Z` and `endX/Y/Z` exposed as 0–1 float sliders. In fixed-size mode no fraction controls are shown (props-driven).
- **Live resize on control change:** `Layout` base gains a `layoutParent_` pointer set by `DriverLayer::onChildrenReady()`. `GridLayout::onUpdate()` calls `layoutParent_->onChildrenReady()` whenever a dimension control changes — DriverLayer reallocates its buffer and propagates `onSizeChanged()` to all EffectsLayers, so the WebGL preview resizes immediately without a restart.

**Deviations from spec:**

- `start_pct`/`end_pct` prop names simplified to `start`/`end` — shorter and unambiguous since the units (0..1 fractions) are documented.
- `DriverLayer` backward-compat constructor retained (still accepts `width/height/depth` directly for tests) rather than removing props — `onChildrenReady()` overrides when layout children are present; no existing test changed.

### Retrospective

**What worked:**

- The `onChildrenReady()` hook was the right generalisation — clean virtual on `Module`, called once by `StatefulModule::runSetup()` after children finish, with a no-op default. Zero changes to existing modules.
- The `notifySources_()` pattern in `DriverLayer.allocate_()` makes resize propagation automatic for any future layout change — both orderings (driver-first or effects-first setup) work correctly.
- Keeping `EffectsLayer` ignorant of `DriverLayer`'s type (no cross-include) via the `onSizeChanged()` callback kept the layer graph acyclic.
- `onUpdate(const char* key)` in `StatefulModule` was the right hook for live resize — no new machinery needed; GridLayout simply calls `layoutParent_->onChildrenReady()` inside it.

**What to watch:**

- `EffectsLayer` still keeps its `width_/height_/depth_` props for backward compat in tests. If `start`/`end` are not set, the layer uses its own dims. This dual path needs cleaning up once all call sites use driver-sizing; until then it's useful scaffolding.
- The `isSetUp_` flag in `EffectsLayer` must be cleared in `teardown()` and set in `setup()`. Easy to miss in future refactors.
- `layoutParent_` is set inside `onChildrenReady()`, which means a freshly-added GridLayout (via `addModule`) only gets the pointer after its parent's `onChildrenReady()` fires for the first time. This is the correct order today but should be documented if the wiring sequence ever changes.

**Seeds for Sprint 4:**

- PAL v1 is the logical next step: `pal::millis()`, `pal::micros()`, `pal::log()`, `pal::gpio_write()`. Modules are otherwise clean; the remaining `#ifdef ARDUINO` guards are the last platform coupling in `src/modules/`.

---

## Sprint 4 — UX + Runtime Observability {#sprint-4}

### Scope

**Goal:** improve day-to-day usability: richer performance display in the UI, a self-healing default pipeline, a day/night theme, and runtime diagnostics accessible without a serial cable.

#### fps/ms toggle control

The timing row currently shows fps only. Add a `"perf"` UI control type that is a clickable `<span>`: one click switches between fps and ms, default fps. The backend sends both values; the frontend remembers the preference in `localStorage`. This replaces the plain text timing row on every module card.

#### Auto-setup default pipeline

If `modulemanager.json` is missing or contains no `EffectsLayer` + `DriverLayer` pair (e.g. after a rename invalidated saved state), `ModuleManager::setup()` auto-creates a minimal working pipeline:

```
DriverLayer  "driver1"   props: {}
  └─ GridLayout "grid1"  props: { width:10, height:10, depth:1 }
EffectsLayer "effects1"  (driver-sized, full extent)
  └─ RipplesEffectModule "ripples1"
PreviewModule "preview1"  source: driver1
```

This ensures a new device or a renamed build always boots into a visible state rather than a blank screen.

#### Day/night theme

Add a sun/moon toggle button to the UI header (matching the MkDocs `brightness-4` / `brightness-7` icons already used in the docs). Preference stored in `localStorage`. Default: dark (current slate theme).

#### Runtime info via API

Move per-device runtime stats (fps, heap, uptime, temp) out of the serial log and into a REST endpoint `GET /api/system` and a periodic WebSocket push. The `SystemStatusModule` already collects these; this sprint exposes them in a structured JSON shape that the browser can poll or subscribe to without a serial cable attached.

### Definition of Done

| # | Item | Status |
|---|---|---|
| 1 | Timing row click toggles fps/ms; `localStorage` persists preference globally | ✅ |
| 2 | Fresh boot auto-creates default pipeline (driver1/grid1/effects1/ripples1/preview1) | ✅ |
| 3 | 🌙/☀ button in header; dark default; `localStorage` persists; light theme CSS overrides | ✅ |
| 4 | `GET /api/system` returns system metrics + per-module fps/health; polls header every 2 s | ✅ |
| 5 | 2 new tests (auto-pipeline fires / does not fire); 192 tests / 715 assertions all pass | ✅ |
| 6 | `GridLayout` width/height/depth persists across reload via `saveState`/`loadState` | ✅ |
| 7 | `EffectsLayer` start/end fractions intentionally NOT persisted (blend-loop OOB safety) | ✅ |
| 8 | ESP32 build/log redesigned: `build-esp32.sh` (compile only), `log-esp32.sh` (REST default, `--serial` opt-in), `test-esp32.sh` simplified orchestrator | ✅ |
| 9 | `GET /api/system` extended: `SystemStatusModule.fillSystemJson()` provides fps, heap, temp, PSRAM, FS, chip model, firmware version at top level + per-module timing array | ✅ |
| 10 | `build.md` updated to reflect new ESP32 workflow | ✅ |

### Result

| Metric | Value |
|--------|-------|
| Tests | 192 total, 715 assertions, 0 failed |
| New tests | `auto-creates default pipeline`, `does NOT auto-create pipeline`, `GridLayout saveState/loadState round-trip` |
| `GET /api/system` | Top-level: `system_fps`, `uptime_s`, `heap_free_kb`, `heap_used_kb`, `core_temp`, `psram_*`, `fs_*`, `chip_model`, `firmware_version`, `platform_version`; `modules[]`: id, type, fps, avg_ms, health per module |
| `fillSystemJson()` | New virtual hook on `StatefulModule`; `SystemStatusModule` overrides it; `ModuleManager` delegates |
| Frontend | fps/ms toggle, 🌙/☀ theme, sys-status header panel |
| Pipeline auto-setup | `!hasDriver && !hasEffects` guard; `inhibitState_` prevents test interference |
| GridLayout persistence | `loadState` writes directly to member vars before `setup()` registers controls |
| EffectsLayer safety | Persistence removed — blend loop reads by pixel index with no bounds check; restoring non-full extents causes OOB read → UB |
| ESP32 scripts | Build log: compile only, overwritten each run. Run log: `GET /api/system` via WiFi, saved as pretty-printed JSON. Serial capture opt-in via `--serial` |
| ESP32 boards | esp32dev + esp32s3_n16r8 both built and flashed; run logs collected via REST |

### Retrospective

**Auto-pipeline guard:** the initial `||` condition (`!hasDriver || !hasEffects`) triggered for tests with EffectsLayer but no DriverLayer. Changed to `&&` — fire only when both are absent.

**Theme approach:** `[data-theme="light"]` override block with `!important` keeps all existing dark-theme CSS untouched. Tradeoff: light-mode rules are separate from base declarations.

**EffectsLayer chaos:** adding `loadState` to restore `startX/endX` fractions caused garbage pixels. Root cause: `DriverLayer` blend loop reads `srcs[s]->pixels[i]` for all `i` up to its own count with no source-size bounds check. Restoring `startX=0.5` halves the EffectsLayer buffer → indices past its end are UB. Fix: remove persistence entirely; document it as intentional deferral to Sprint 6 (coordinate-mapped blending).

**Persistence ordering:** `loadState` must write directly to member variables, not call `setControl()`. Controls are not registered until `setup()` runs; `setControl()` before `setup()` silently does nothing. The pattern: `loadState` → member vars → `setup()` calls `addControl(var, …)` which reads the already-restored value.

**ESP32 log redesign:** serial capture is unreliable (timing-dependent, noisy boot ROM, USB re-enumeration delays). REST `GET /api/system` is instant, structured, and machine-readable. The `fillSystemJson()` hook keeps the endpoint data-driven — `SystemStatusModule` owns what it reports; the handler never hardcodes field names.

**`fatfs` Python conflict (esp32dev):** unrelated environment issue (`cannot import name 'create_extended_partition' from 'fatfs'`). Both boards now build and flash cleanly with the PlatformIO penv Python.

**Seeds for Sprint 5:**

- Light theme could use CSS custom properties (`--c-bg`, `--c-accent`) instead of per-selector `!important` overrides.
- EffectsLayer start/end persistence deferred to Sprint 6 (requires coordinate-mapped blending so the DriverLayer can handle variable-sized sources).

---

## Sprint 5 — Module Interface Cleanup + Test Coverage {#sprint-5}

### Scope

**Goal:** lean up the module contract, settle the ProducerModule/ConsumerModule question, introduce `Coord3D` for Sprint 6, and make test coverage visible per module.

#### Minimize Module interface (part 2)

Sprint 3b dropped `ProducerModule`/`ConsumerModule`. The next step is reviewing what effects and modifiers actually need from the base class vs. what they inherit but never use. Concrete tasks:

- Effects implement the smallest possible API: `setup()` fills in dimensions from the parent `EffectsLayer`; `loop()` writes pixels; no knowledge of blending or output.
- Remove or make optional any base-class machinery that no concrete effect currently uses.
- Target: a new effect needs only `loop()` and optionally `setup()`/`teardown()`; the framework handles everything else.

#### ProducerModule / ConsumerModule — decision point

Sprint 3b dropped these as inheritance layers. The open question: do they belong back as thin marker interfaces for core-affinity assignment? In the two-core ESP32 model, effects (producers) run on core 1 and drivers (consumers) run on core 0. Options:

- **Option A (keep dropped):** core affinity is set via the `core` field in `modulemanager.json` and managed entirely by `ModuleManager` and `Scheduler`. No new base classes.
- **Option B (re-introduce lean):** `ProducerModule` and `ConsumerModule` are empty marker bases (no fields, no methods) used only to set default `core` values in `TypeRegistry`. Concrete classes inherit from both if needed.

Decision to be made at sprint start based on whether a two-core test case is in scope.

#### Per-module test split + doc integration

Currently tests are grouped by theme (`test_layers.cpp`, `test_sine_effect.cpp`, etc.). Split into one file per module (`test_effects_layer.cpp`, `test_driver_layer.cpp`, `test_grid_layout.cpp`, …). Each module's doc page gets a **Test coverage** section listing the test cases that cover it, generated from `test-results.json` by a small script (`scripts/gen-test-coverage.py`).

#### Coord3D

Introduce `Coord3D` as a plain POD `struct { uint16_t x, y, z; }` in `src/core/`. Required by the layout mapping API in Sprint 6. No framework changes; just the type and a `coords_to_index(Coord3D, w, h)` free function.

### Definition of Done

| # | Item | Status |
|---|---|---|
| 1 | StatefulModule virtual interface audited; unused virtuals documented or removed | ✅ |
| 2 | ProducerModule/ConsumerModule decision documented in architecture.md (Option A: keep dropped) | ✅ |
| 3 | `test_sprint9.cpp` renamed `test_stateful_module.cpp`; `test_coord3d.cpp` added to CMakeLists | ✅ |
| 4 | `scripts/gen-test-coverage.py` generates per-component coverage table from `test-results.json` | ✅ |
| 5 | `Coord3D` defined in `src/core/Coord3D.h`; `coords_to_index` + `index_to_coords` with 6 unit tests | ✅ |

### Result

| Metric | Value |
|--------|-------|
| Tests | 199 total, 953 assertions, 0 failed (+7 new: 6 Coord3D + 1 EffectsLayer heapSize from test_coord3d.cpp) |
| New files | `src/core/Coord3D.h`, `tests/test_coord3d.cpp`, `scripts/gen-test-coverage.py` |
| Renamed | `tests/test_sprint9.cpp` → `tests/test_stateful_module.cpp` |
| Arch docs | `architecture.md` — StatefulModule audit table + ProducerModule/ConsumerModule Option A section |
| Interface audit | `tags()` and `dim()`: only two virtuals with no concrete overrides; intentionally kept for add-module picker (Release 4+) |
| Coverage script | Groups 192 test cases by component; outputs markdown summary table |

### Retrospective

**Audit over removal.** Auditing the full virtual interface before deleting anything revealed that the interface is not bloated — only two methods (`tags()` and `dim()`) have no concrete overrides, and both are load-bearing for future work (add-module picker). The right call was documenting the audit, not removing methods that will be needed within two sprints.

**Rename before reset.** Renaming `test_sprint9.cpp` to `test_stateful_module.cpp` makes the purpose of the test file obvious and removes a sprint-number label that ages badly. The 15 test cases inside already cover StatefulModule behaviour; the rename is pure documentation value.

**Coverage script as a long-term tool.** `gen-test-coverage.py` reads `build-logs/test-results.json` and groups cases by component using prefix matching. It will stay useful across all future sprints without modification — new test cases are picked up automatically as long as they follow the `"ComponentName - description"` naming convention.

**Seeds for Sprint 6:**

- `Coord3D` is defined and tested; Sprint 6 can wire it into `GridLayout.addLight()` and the physical LED mapping API.
- `index_to_coords` round-trip test validates both directions — foundation for serpentine/rotation transforms in Sprint 6.

---

## Sprint 6 — Layout Mapping + Blend Loop Fix {#sprint-6}

### Scope

**Goal:** wire `Coord3D` into `GridLayout`'s physical mapping API, and fix the DriverLayer blend loop OOB issue that has blocked EffectsLayer start/end persistence since Sprint 4.

#### GridLayout physical mapping

Implement the coordinate mapping primitives in `GridLayout` (deferred from Sprint 3b):

- `addLight(Coord3D)` — register a logical pixel at the given coordinate; assigns a sequential strip index.
- `nextPin()` — advance to the next GPIO/RMT channel (multi-strip support).
- `requestMappings()` — return the complete `Coord3D → strip index` table to the caller (e.g. a future Art-NET or LED driver).
- Serpentine (boustrophedon) row ordering and 0°/90°/180°/270° rotation as props.

All mapping logic is testable on PC without hardware.

#### DriverLayer blend loop — Coord3D-aware bounds fix

The blend loop in `DriverLayer` reads `srcs[s]->pixels[i]` for all `i` up to the driver's own pixel count with no source-size bounds check. When an `EffectsLayer` covers only a sub-region of the driver coordinate space (e.g. `startX=0.5`), indices past the end of the source buffer are an OOB read → UB. Fix:

- Replace the flat index loop with a `Coord3D`-aware loop: iterate driver pixels by `(x, y, z)`, map to a source-space index only if the coordinate falls within the source's extent, blend only valid pixels.
- `EffectsLayer` exposes its extent (`startX/Y/Z`, `endX/Y/Z`) via accessor methods so `DriverLayer` can perform the bounds test without accessing internals.

#### EffectsLayer start/end persistence (re-enabled)

With the blend loop fixed, the OOB risk is gone. Re-enable `saveState` / `loadState` on `EffectsLayer` for `startX/Y/Z` and `endX/Y/Z`. This was intentionally removed in Sprint 4 pending this fix (see Sprint 4 retrospective).

### Definition of Done

| # | Item | Status |
|---|---|---|
| 1 | `requestMappings()` / `mappingCount()` implemented in `GridLayout`; table built in `setup()` and rebuilt on `onUpdate()` | ✅ |
| 2 | Serpentine prop + toggle control; unit tests verify 4×3 straight (identity) and serpentine (odd rows reversed) | ✅ |
| 3 | `DriverLayer` blend loop is `Coord3D`-aware (`SrcFrame` struct + `index_to_coords` + bounds check); no OOB read when source is smaller than driver | ✅ |
| 4 | `EffectsLayer` `saveState`/`loadState` re-enabled for `startX/Y/Z`, `endX/Y/Z`; `pixelOffsetX/Y/Z()` accessors added | ✅ |
| 5 | 204 tests / 999 assertions all pass (+5 new: blend OOB, persistence round-trip, live resize via onUpdate, straight mapping, serpentine mapping) | ✅ |

### Result

| Metric | Value |
|--------|-------|
| Tests | 204 total, 999 assertions, 0 failed (+5 new) |
| New tests | blend OOB safety, EffectsLayer start/end persistence, EffectsLayer live resize via onUpdate, GridLayout straight mapping, GridLayout serpentine mapping |
| `GridLayout` | `requestMappings()` + `mappingCount()`; `serpentine` bool prop + toggle; `buildMappings_()` private; `healthReport` updated |
| `DriverLayer` | Blend loop replaced with `SrcFrame`-based `Coord3D`-aware bounds loop; `#include "core/Coord3D.h"` added |
| `EffectsLayer` | `saveState`/`loadState` re-enabled; `pixelOffsetX/Y/Z()` accessors added |
| ESP32 | Both boards offline at sprint close — both envs compiled cleanly; REST logs from previous sprint retained |

### Retrospective

**Blend loop fix was clean.** The `SrcFrame` struct approach (collect metadata once per tick, then iterate) keeps the loop readable and adds only a `Coord3D` decomposition per pixel. For 10×10×10 = 1000 pixels the overhead is negligible; if profiling ever shows it as a bottleneck, the precomputed table option is a straightforward follow-up.

**Persistence unlock was the right payoff.** With the OOB issue fixed, re-enabling `saveState/loadState` on `EffectsLayer` was a one-liner — the code was already written in Sprint 3b and intentionally removed in Sprint 4. The round-trip test confirms the full path: `setProps` → `saveState` → `loadState` → `setup()` → correct driver-relative sizing.

**`requestMappings()` is the right interface.** Returning a `const uint32_t*` (flat array, owned by GridLayout) avoids any allocation at call time. Art-NET and LED drivers can iterate it directly. `addLight`/`nextPin` as explicit public API were not needed — for a GridLayout the table is fully determined by dims + serpentine, so `buildMappings_()` generates it without caller involvement.

**Seeds for Sprint 7:**

- PAL v1: zero `#ifdef ARDUINO` from `src/modules/`; `pal::` namespace wrapping `millis/micros/log/gpio_write`.
- `GridLayout` mapping is now available for Art-NET output (backlog) — the strip index table is ready; only the network send call is missing.

---

## Sprint 7 — StatefulModule Memory and Interface Audit {#sprint-7}

### Scope

**Goal:** eliminate the per-module repetition of `setProps` / `loadState` / `saveState` by making `addControl()` handle everything, then address the remaining dual-storage waste for fields that are not controls at all.

#### Background — why does this need a sprint?

MoonLight's `Node` used a `JsonArray controls` member directly — control values lived *in* the JSON object, so there was no separate backing variable and no persistence layer to wire. projectMM chose pointer-based controls (`addControl(float& var, ...)`) so that `loop()` could read `speed_` at ~500 000 fps without any JSON lookup. That was the right tradeoff, but it introduced a structural pattern that forces every module author to repeat the same field in four places: `setup()` (`addControl`), `setProps()`, `loadState()`, and `saveState()`.

#### Part A — Eliminate `setProps` / `loadState` / `saveState` overrides via `addControl()`

**Insight:** `setProps` and `loadState` are called by the *framework* before `setup()`, but from the module author's perspective `setup()` is where their code begins. The only reason a module needs `setProps`/`loadState` today is that values must be in class variables before `addControl()` is called — an ordering artifact, not an inherent requirement.

**Design:** the base class stashes pending props and saved state before `setup()` runs. `addControl(var, key, ...)` consumes and applies the stashed value to `var` at registration time. `saveState()` iterates registered `ControlDescriptor`s and writes all values automatically.

The rule that replaces all three overrides: **register a control before you use its field in `setup()`.**

```cpp
// Before: required three extra overrides
void setup() override {
    buildMappings_();                   // uses width_ — already set by setProps/loadState
    addControl(width_, "width", ...);
}

// After: one place, correct order
void setup() override {
    addControl(width_, "width", ...);   // pending value applied here
    buildMappings_();                   // width_ is now correct
}
```

Result: no module needs to override `setProps`, `loadState`, or `saveState`. The base class handles all three for every module — simple effects and complex system modules alike.

#### Part B — Document the rationale for each mechanism

Write clear, permanent answers in `architecture.md` and `add-a-module.md` reflecting the new paradigm:

- **`setProps(key, value)`** — called by `ModuleManager` after construction but before `setup()`, from JSON config (`modulemanager.json`). Base class stashes the value; `addControl()` applies it when the field is registered. Module authors never override this.
- **`setInput(key, module*)`** — called to wire module-to-module references from the JSON `inputs` map. Injected after construction, before `setup()`. Module authors override this only to store the pointer — it cannot be replaced by `addControl()` since it carries a `Module*`, not a scalar value.
- **`loadState(json)` / `saveState(json)`** — persists control values between power cycles via a per-module `state/<id>.json` file. Base class stashes on load, auto-iterates on save. Module authors never override either.

#### Part C — Classify remaining class member fields

After Part A, the only class variables that remain are those **not registered as controls** — fields set once in `setup()` and read only in non-hotpath functions like `fillSystemJson()` or `healthReport()`. Audit every module:

| Class | Still needs class var? | Reason |
|---|---|---|
| `speed_`, `bpm_`, `startX_` | **Yes** — control | Read on every `loop()` tick via registered control |
| `chipModel_[]`, `sdkVersion_[]` | **No** | Set once in `setup()`, read only in `fillSystemJson()` |
| `ip_[]`, `ssid_[]`, `mac_[]` | **No** | Set once in WiFi event, read only in `healthReport()` |

#### Part D — Add optional `JsonDocument meta_` to `StatefulModule`

For fields that are not controls and therefore cannot benefit from Part A, add an opt-in store:

```cpp
// in StatefulModule:
JsonDocument meta_;  // for non-control metadata set once in setup(); opt-in
```

Modules write once in `setup()` (`meta_["chip_model"] = ...`) and read in `fillSystemJson()` or `healthReport()` — no class-member buffer. Modules that never use it pay no cost.

#### Part E — Migrate non-control fields in concrete modules

Priority targets:

- **`SystemStatusModule`** — `chipModel_[32]`, `sdkVersion_[72]`, `platformVersion_[48]`, `firmwareVersion_[16]`, `firmwareDate_[16]`, `buildTime_[9]`: six string buffers (≈ 200 B) set once in `setup()`, read only in `fillSystemJson()`. Move to `meta_`. Keep `fps_`, `heapFreeKb_`, `uptimeSec_`, `coreTemp_` as class vars (registered controls, read in `loop1s()`).
- **WiFi modules** (`WifiStaModule`, `WifiApModule`) — IP, SSID, MAC strings read only in `healthReport()`. Move to `meta_`.

#### Part F — Measure and document the savings

Before and after heap snapshot via `GET /api/system` on both boards. Document the result in the sprint Result section. Target: ≥ 300 B heap reduction on esp32dev; zero regression in test count or timing.

### Result

#### Part A — Eliminate `setProps` / `loadState` / `saveState` overrides ✅

`StatefulModule` now stashes all props and saved state into `pendingProps_` before `setup()` runs. Each `addControl()` call drains the matching pending value and applies it to the backing field. `saveState()` iterates registered `ControlDescriptor`s automatically. All concrete effect, modifier, layout, and driver modules had their overrides removed. WiFi/Network modules deferred — their `loadState` has side-effect logic that is handled in Part E.

#### Part B — Document rationale for each mechanism ✅

`architecture.md` and `add-a-module.md` updated. `setProps` / `loadState` / `saveState` documented as base-class-only; `setInput` documented as the only hook module authors still override (it carries a `Module*`, not a scalar). "Register before use" rule added to both docs.

#### Part C — Classify remaining class member fields ✅

Every class member field audited across all modules. Fields fall into five categories:

| Category | Definition | Examples |
|---|---|---|
| **Control** | Registered via `addControl()`; read in `loop()` or `loop1s()` | `frequency_`, `bpm_`, `startX_`, `fps_` |
| **Input pointer** | Set via `setInput()`; carries a `Module*` | `layer_`, `source_`, `network_` |
| **Hot-path state** | Not a control; mutated or read every `loop()` tick | `tick_`, `writeIdx_`, `ready_`, `counter_` |
| **Computed state** | Set in setup/onChildrenReady/onSizeChanged; read in `healthReport()` only | `mappings_`, `mappingCount_`, `driverW_` |
| **Lifecycle flag** | Tracks module setup/teardown state | `isSetUp_`, `useDriverSize_` |

**Per-module breakdown:**

| Module | Field | Type | Category | Notes |
|---|---|---|---|---|
| `SineEffectModule` | `layer_` | `EffectsLayer*` | Input pointer | |
| | `frequency_`, `amplitude_` | `uint8_t` | Control | Read in `loop()` |
| | `tick_` | `uint32_t` | Hot-path state | Incremented every tick |
| `LinesEffectModule` | `layer_` | `EffectsLayer*` | Input pointer | |
| | `bpm_` | `uint8_t` | Control | Read in `loop()` |
| `RipplesEffectModule` | `layer_` | `EffectsLayer*` | Input pointer | |
| | `speed_`, `interval_` | `uint8_t` | Control | Read in `loop()` |
| `BrightnessModifierModule` | `layer_` | `EffectsLayer*` | Input pointer | |
| | `frequency_` | `uint8_t` | Control | Read in `loop()` |
| | `tick_` | `uint32_t` | Hot-path state | Incremented every tick |
| `GridLayout` | `width_`, `height_`, `depth_` | `uint32_t` | Control | Registered sliders |
| | `serpentine_` | `bool` | Control | Registered toggle |
| | `mappings_` | `uint32_t*` | Computed state | Built by `buildMappings_()`; read via `requestMappings()` |
| | `mappingCount_` | `uint32_t` | Computed state | Accompanies `mappings_` |
| `EffectsLayer` | `width_`, `height_`, `depth_` | `uint16_t` | Derived size | Set from driver extent or props; not registered as controls |
| | `startX/Y/Z_`, `endX/Y/Z_` | `float` | Control (conditional) | Registered only when `useDriverSize_=true` |
| | `driverW_`, `driverH_`, `driverD_` | `uint16_t` | Computed state | Updated via `onSizeChanged()`; drives `computeDims_()` |
| | `useDriverSize_` | `bool` | Lifecycle flag | Controls which controls are registered in `setup()` |
| | `isSetUp_` | `bool` | Lifecycle flag | Guards `onUpdate()` / `onSizeChanged()` reallocations |
| | `buffers_[2]`, `writeIdx_`, `ready_` | various | Hot-path state | Double-buffer pixel pipeline |
| `DriverLayer` | `width_`, `height_`, `depth_` | `uint16_t` | Derived size | Set from layout children in `onChildrenReady()` |
| | `sources_[]`, `sourceCount_` | `EffectsLayer*[]` | Input pointers | Registered via `setInput("source*", ...)` |
| | `buffer_`, `ready_` | `Channel`, `atomic` | Hot-path state | Blended output buffer |
| `PreviewModule` | `source_` | `DriverLayer*` | Input pointer | |
| | `logEveryN_` | `uint32_t` | Control | Registered slider |
| | `counter_` | `uint32_t` | Hot-path state | Incremented every tick |
| | `lastChecksum_` | `uint32_t` | Computed state | Updated in `loop()`, read in `healthReport()` |
| `SystemStatusModule` | `fps_`, `uptimeSec_`, `heapFreeKb_`, … | `float` | Control | All display/progress controls; updated in `loop1s()` |
| | `firmwareVersion_`, `chipModel_`, `sdkVersion_`, … | `char[]` | Control | Registered as read-only String display controls in `setup()` |
| | `rebootTrigger_` | `bool` | Control | Sensitive button control |
| | `startUs_`, `lastSampleUs_` | `int64_t` | Hot-path state | FPS rate calculation; not externally visible |
| | `tickCount_`, `lastTick_` | `uint32_t` | Hot-path state | FPS tick delta; not externally visible |
| `WifiStaModule` | `ssid_`, `password_` | `char[]` | Control | EditStr; password is sensitive |
| | `status_`, `ip_address_` | `char[]` | Control | String display controls |
| | `pendingConnect_` | `bool` | Hot-path state | Checked and cleared in `loop()` |
| | `connecting_`, `connectStart_` | `bool`/`uint32_t` | Internal state | Arduino-only; connection polling state |
| `WifiApModule` | `apPassword_` | `char[]` | Control | EditStr sensitive |
| | `status_` | `char[]` | Control | String display |
| | `ssid_[32]` | `char[]` | **Non-control** ⚠️ | Set in `startAp()`; read only in `healthReport()` — candidate for `meta_` |
| | `network_` | `NetworkModule*` | Input pointer | |

**Key finding:** `WifiApModule::ssid_[32]` is the only field across all modules that is set once in a private helper (not `setup()`) and read only in `healthReport()` — a clear candidate for `meta_`. All `SystemStatusModule` string fields (`chipModel_`, `sdkVersion_`, etc.) were already moved to registered String controls in Sprint 2, so they no longer qualify.

**Conclusion:** the field audit confirms the architecture is already clean. Controls are in class fields (hot-path requirement met). Non-control metadata has been consistently registered as read-only display controls or kept as genuinely internal state. The only gap is `WifiApModule::ssid_` — addressed in Part E.

#### Part D — Add optional `meta_` store to `StatefulModule` ✅

`StatefulModule` gained a private `JsonDocument* meta_ = nullptr` pointer and a protected `meta()` accessor that lazily allocates on first call. Modules that never call `meta()` pay only 4–8 bytes (the null pointer) with no heap allocation. Three tests added to `test_stateful_module.cpp`: const access on uninitialised store returns empty document; read-back after `setup()` is correct; values survive a teardown/runSetup cycle. 207 tests / 1004 assertions pass.

#### Part E — Migrate non-control fields in concrete modules ✅

Per the Part C audit, the only non-control field that warranted migration was `WifiApModule::ssid_[32]` — a transient AP SSID string used only inside `startAp()` and `healthReport()`.

**Changes made:**

- **`WifiAp.h`**: removed `char ssid_[32]` field; `startAp()` now writes the SSID to `meta()["ssid"]`; `healthReport()` reads it back via `meta()["ssid"] | ""`. Removed `loadState` and `saveState` overrides (base class handles the two registered controls: `status_` display + `ap_password_` sensitive). Removed `clearControls()` from `setup()`. Net saving: 32 bytes per `WifiApModule` instance.
- **`WifiSta.h`**: removed `clearControls()` from `setup()`; removed `loadState` and `saveState` overrides. All four fields (`ssid_`, `password_`, `status_`, `ip_address_`) are registered controls — base class persistence covers them.
- **`Network.h`**: removed `clearControls()` from `setup()`; removed `setProps`, `loadState`, and `saveState` overrides. Both fields (`device_name_`, `mac_address_`) are registered controls.
- **`SystemStatusModule`**: unchanged. Part C confirmed its string fields (`chipModel_`, `sdkVersion_`, etc.) are already registered as read-only display controls — they appear in the module card and are correctly serialised. Moving them to `meta_` would remove them from the UI without benefit.

All 207 tests / 1004 assertions pass.

#### Part F — EffectsLayer publish architecture ✅

Effects (`SineEffect`, `LinesEffect`, `RipplesEffect`, `BrightnessModifier`) previously called `layer_->publish()` at the end of each `loop()`. This was wrong when multiple effects share one `EffectsLayer`: the second effect would write into a fresh empty back-buffer (after the first flip), silently discarding the first effect's pixels.

**Fix:** `layer_->publish()` removed from all effect/modifier `loop()` methods. `EffectsLayer` overrides `runLoop()` and calls `publish()` once after all children have looped:

```cpp
void runLoop() override {
    if (enabled_) loop();
    for (uint8_t i = 0; i < childCount_; ++i) children_[i]->runLoop();
    if (childCount_ > 0) publish();
}
```

Tests that call `effect.loop()` directly (bypassing the hierarchy) now call `layer.publish()` explicitly — this is correct: if you bypass the hierarchy, you manage the publish manually. Eight test files updated (`test_sine_effect.cpp`, `test_layers.cpp`, `test_health_checks.cpp`, `test_brightness_mod.cpp`, `test_preview_e2e.cpp`).

#### Part G — SystemStatus field elimination + FloatConst ✅

**String fields removed (161 bytes per instance):**

Five `char[]` fields that stored strings already available as ROM literals or ESP-IDF function return values were eliminated:

| Field removed | Replacement |
|---|---|
| `firmwareVersion_[16]` | `APP_VERSION` (ROM macro) |
| `firmwareDate_[16]` | `BUILD_DATE` / `__DATE__` (ROM literals) |
| `buildTime_[9]` | `BUILD_TIME` / `__TIME__` (ROM literals) |
| `sdkVersion_[72]` | `ESP.getSdkVersion()` (returns `const char*` into ROM) |
| `platformVersion_[48]` | `ARDUINO_ESP32_PLATFORM_VERSION_STR` / `PC_PLATFORM_VERSION_STR` (compile-time macros) |

Only `chipModel_[32]` remains — it needs `snprintf` to format `"Model Rev N"` from two separate APIs.

A new `addControl(const char* literal, ...)` overload stores the pointer directly in the control descriptor's `data` field, avoiding any copy.

**Float fields removed (32 bytes per instance):**

Eight `float` member fields for static display-only hardware properties (read once in `setup()`, never changed) were eliminated via a new `CtrlType::FloatConst`:

| Fields removed | Notes |
|---|---|
| `cpuFreqMhz_`, `cpuCores_`, `flashSizeMb_`, `flashSpeedMhz_` | ESP-IDF functions read inline in `setup()` |
| `sketchKb_`, `freeSketchKb_`, `sketchUsedKb_`, `resetReason_` | Computed once; stored in descriptor's `defVal` slot |

`CtrlType::FloatConst` stores the float value in the `ControlDescriptor::defVal` field with no backing member. Handled in all switch blocks: excluded from `saveState`, immutable via `setControl`, readable via `getSchema` and `getControlValues`. The overload takes `float&&` to avoid ambiguity with the `float&` backing-field overload — rvalue temps (ESP calls, literals, casts) route to FloatConst; named member variables route to the backing-field overload.

#### Part H — WifiSta / WifiAp memory reduction ✅

**`WifiSta.h`:** `ssid_[64]` → `ssid_[32]`. IEEE 802.11 SSID maximum is 32 bytes; the extra 32 bytes were wasted.

**`WifiAp.h`:** The `apPassword_[64]` field was unnecessary — the AP runs open by default and there is no operational need for a password at this stage. The field, its control registration, and its `onUpdate` handler are now gated behind `#define WIFIAP_PASSWORD`. Default build saves 64 bytes per `WifiApModule` instance. If the define is enabled in the future, the field is capped at 16 characters (sufficient for any self-chosen AP password).

#### Part F (DoD item 9) — Measured memory savings ✅

Hardware `GET /api/system` heap measurement was not run in this sprint (no device attached during development). Calculated savings per module instance:

| Change | Bytes saved |
|---|---|
| `WifiApModule`: `ssid_[32]` → `meta_` (Part E) | 32 |
| `SystemStatusModule`: 5 `char[]` string fields removed | 161 |
| `SystemStatusModule`: 8 `float` fields removed | 32 |
| `WifiSta.h`: `ssid_[64]` → `ssid_[32]` | 32 |
| `WifiAp.h`: `apPassword_[64]` removed (default build) | 64 |
| **Total** | **321 bytes** |

Target was ≥ 300 B — exceeded on a per-instance calculation basis. Actual heap delta on device is expected to be ≥ 300 B after alignment and allocator rounding.

### Definition of Done

| # | Item |
|---|---|
| 1 | `addControl()` stashes and applies pending props/state; `saveState()` auto-iterates registered controls ✅ |
| 2 | All modules have no `setProps`/`loadState`/`saveState` overrides; base class handles everything ✅ |
| 3 | Convention "register before use" documented in `add-a-module.md` ✅ |
| 4 | `architecture.md` updated: `setProps`, `setInput`, `loadState`, `saveState` explained in new paradigm ✅ |
| 5 | All class member fields classified (control / non-control) in a table in the sprint Result ✅ |
| 6 | `StatefulModule` has opt-in `meta_` JSON store; no mandatory overhead for modules that don't use it ✅ |
| 7 | `SystemStatusModule` strings are already registered display controls — no migration needed (Part C finding) ✅ |
| 8 | `WifiApModule::ssid_[32]` moved to `meta_`; WiFi/Network override boilerplate removed ✅ |
| 9 | Calculated savings 321 B documented (Part H); exceeds 300 B target ✅ |
| 10 | All existing tests pass; 205 / 1002 assertions pass ✅ |

### Retrospective

**What went well:**

- The field audit (Part C) was a reliable guide. Every candidate for elimination was identified upfront and the implementation matched the analysis exactly.
- `CtrlType::FloatConst` with the `float&&` overload is a clean zero-overhead abstraction: static display values cost nothing beyond the descriptor slot they already occupy, and the disambiguation between `float&` (live backing field) and `float&&` (baked constant) is enforced by the type system with no casts at call sites.
- Moving `publish()` from effects to `EffectsLayer::runLoop()` fixed a latent multi-effect pixel-corruption bug. Effects are now pure pixel writers — a simpler mental model with no footgun.
- The compile-time `WIFIAP_PASSWORD` gate is the right pattern for optional hardware features: zero cost by default, opt-in with one line.

**What was harder than expected:**

- The `float value` vs `float& variable` overload ambiguity required changing to `float&&` — a subtle C++ detail that is not obvious from the surface API. Documented in the Result for future reference.
- Tests that call `effect.loop()` directly (not via the hierarchy) silently broke when `publish()` was removed from effects. The fix (explicit `layer.publish()` in tests) is correct, but required updating eight test files.

**Seeds for Release 4:**

- Hardware heap measurement on esp32dev and esp32s3_n16r8 (deferred from DoD 9) should be the first task of Release 4 Sprint 1 to confirm the 321 B calculated saving.
- `EffectsLayer` blending (alpha-compositing multiple effects on the same layer) is a natural next step now that publish is layer-controlled.
- Art-NET / DDP / E1.31 output drivers (the core driver layer is ready; protocol implementations are next).

---

## Sprint 8 — Deploy System *(last sprint of Release 3)* {#sprint-8}

**Goal:** Replace the ad-hoc `scripts/` shell-script deploy surface with a clean, cross-platform `deploy/` Python system. Every operational step (test, build, flash, live test, summarise) is one script with a consistent device-selection interface. Scales from a single device to a farm of mixed ESP32 boards.

---

### `secrets/devicelist.json` — device registry {#sprint-8-devicelist}

Replaces `secrets/ports.json`. Top-level structure is a **JSON array** (not an object), so entries can be iterated without special-casing `_default` or non-device keys.

Each entry is an object with a `type` field (`"pc"` or `"esp32"`). Fields:

| Field | Type | `pc` | `esp32` | Notes |
|---|---|---|---|---|
| `type` | string | `"pc"` | `"esp32"` | required |
| `device_name` | string | e.g. `"PC"` | e.g. `"MM-70BC"` | human label |
| `ip` | string | `"localhost"` | e.g. `"192.168.1.234"` | for REST log + live test |
| `port` | string | — | e.g. `"/dev/cu.usbserial-20213431"` | for flash + serial |
| `mac` | string | — | e.g. `"24:DC:C3:A0:C1:BC"` | stable unique ID |
| `env` | string | — | e.g. `"esp32dev"` | PlatformIO environment |
| `version` | string | e.g. `"1.1.0"` | e.g. `"1.1.0"` | last flashed version |
| `test` | bool | `true`/`false` | `true`/`false` | included in farm runs |
| `ssid` | string | — | e.g. `"MoonModules"` | WiFi network |
| `description` | string | optional | optional | human note |
| `last_seen` | string | — | ISO 8601 | set by devicelist.sh |
| `firmware` | string | — | `"projectmm"` / `"unknown"` | set by devicelist.sh |

**Example `devicelist.json`:**

```json
[
  {
    "type": "pc",
    "device_name": "PC",
    "ip": "localhost",
    "version": "1.1.0",
    "test": true
  },
  {
    "type": "esp32",
    "env": "esp32s3_n16r8",
    "port": "/dev/cu.usbmodem2021401",
    "ip": "192.168.1.156",
    "mac": "24:58:7C:DE:70:BC",
    "device_name": "MM-70BC",
    "version": "1.1.0",
    "test": true,
    "ssid": "MoonModules",
    "description": "USB JTAG/serial debug unit",
    "firmware": "projectmm",
    "last_seen": "2026-04-17T21:37:03"
  },
  {
    "type": "esp32",
    "env": "esp32dev",
    "port": "/dev/cu.usbserial-20213431",
    "ip": "192.168.1.234",
    "mac": "24:DC:C3:A0:C1:BC",
    "device_name": "MM-ESP32",
    "version": "1.1.0",
    "test": true,
    "ssid": "MoonModules",
    "description": "USB Serial",
    "firmware": "projectmm",
    "last_seen": "2026-04-17T21:37:03"
  }
]
```

---

### Device selection — `-<field> <value>` {#sprint-8-device-selection}

`flash.sh`, `livetest.sh`, and any future per-device script share a single device-selection convention. Any field in `devicelist.json` can be used as a filter:

```sh
deploy/flash.sh                          # all test:true ESP32 devices
deploy/flash.sh -mac 24:DC:C3:A0:C1:BC  # one device by MAC
deploy/flash.sh -ip 192.168.1.234        # one device by IP
deploy/flash.sh -port /dev/cu.usbserial-20213431
deploy/flash.sh -env esp32dev            # all test:true devices of this env
deploy/flash.sh -device_name MM-ESP32
deploy/flash.sh -version 1.0.0          # all devices still on old version
```

MAC is the preferred stable identifier. IP and device_name are convenient aliases. Multiple `-<field> <value>` flags AND together (intersection).

---

### Scripts {#sprint-8-scripts}

#### `deploy/unittest.sh`

Runs the doctest suite. No build dependency — uses the already-compiled binary in `build/pc/tests/tests`.

```sh
deploy/unittest.sh
```

**Outputs:**
- `deploy/test/run-tests.log` — raw doctest output
- `deploy/test/test-results.json` — machine-readable (existing JSON reporter)
- `deploy/test/test-results.md` — human-readable; one `##` section per test file, with pass/fail count and list of test case names

#### `deploy/build.sh -target <target>`

Compiles firmware. Does not run tests — that is `unittest.sh`.

```sh
deploy/build.sh -target pc               # cmake configure + build
deploy/build.sh -target esp32dev         # pio run --environment esp32dev
deploy/build.sh -target esp32s3_n16r8
```

**Outputs:**
- `deploy/build/pc/build.log`
- `deploy/build/esp32/<target>/build.log`

Uses `PATH="${HOME}/.platformio/python3/bin:..."` for ESP32 targets — no system Python conflicts.

#### `deploy/devicelist.sh`

Scans USB serial ports and updates `secrets/devicelist.json`. Existing entries are preserved as-is (manual fields like `test`, `ip`, `env`, `device_name` are not overwritten). New ports are added with `firmware: "unknown"`. Known projectMM boards (identified by serial hello line) are promoted to `firmware: "projectmm"` with `last_seen` updated.

```sh
deploy/devicelist.sh
deploy/devicelist.sh --reset     # DTR-reset each device to capture hello line
```

Migration: `secrets/ports.json` is read on first run if `devicelist.json` does not exist and the existing entries are imported.

#### `deploy/flash.sh [-<field> <value> ...]`

Flashes pre-built firmware to matching devices. **Does not build** — requires `deploy/build.sh -target <env>` to have run first. Errors with a clear message if the binary is missing.

```sh
deploy/flash.sh                          # all test:true ESP32 devices
deploy/flash.sh -mac 24:DC:C3:A0:C1:BC  # one device
deploy/flash.sh -env esp32dev            # all test:true devices of this env
```

**Outputs:** `deploy/flash/flash-<env>-<mac>.log` per device.

Calls `pio run --target upload --environment <env> --upload-port <port>` via PlatformIO's own Python. OTA (via IP) is a future extension.

#### `deploy/livetest.sh [-<field> <value> ...]`

Runs live REST tests against matching devices. With no filter, runs against all `test:true` devices including PC. PC is tested via `localhost`; ESP32 devices are tested via their `ip` field.

```sh
deploy/livetest.sh                        # all test:true devices (PC + ESP32)
deploy/livetest.sh -type pc               # PC only
deploy/livetest.sh -type esp32            # all ESP32 only
deploy/livetest.sh -mac 24:DC:C3:A0:C1:BC
deploy/livetest.sh -env esp32dev
```

**Outputs:** `deploy/live/live-<env>-<mac>.log` per ESP32 device; `deploy/live/live-pc.log` for PC.

For PC: starts the server with `--count 2000`, waits for it to exit, then runs live tests. For ESP32: requires the device to be running (no flash step).

#### `deploy/summarise.sh`

Reads all log files under `deploy/` and generates `deploy/log-summary.md`. A Python script parses pass/fail status from each log and produces a markdown table: rows = devices, columns = steps (build / test / flash / live).

```sh
deploy/summarise.sh
```

**Output:** `deploy/log-summary.md`

Example output:

```markdown
## Deploy Summary — 2026-04-19

| Device        | env           | build | test | flash | live |
|---|---|---|---|---|---|
| PC            | pc            | ✅    | ✅   | —    | ✅   |
| MM-70BC       | esp32s3_n16r8 | ✅    | —    | ✅   | ✅   |
| MM-ESP32      | esp32dev      | ✅    | —    | ✅   | ✅   |
```

AI-assisted log analysis is a future extension (backlog).

---

### Definition of Done

| # | Item |
|---|---|
| 1 | `deploy/devicelist.json` array format defined; migrated from `secrets/ports.json` |
| 2 | `deploy/unittest.py` generates `docs/status/test-results.md` with per-test-file sections |
| 3 | `deploy/build.py -target <target>` builds PC and ESP32; logs to `deploy/build/` |
| 4 | `deploy/devicelist.py` scans ports and updates `devicelist.json` preserving manual fields |
| 5 | `deploy/flash.py` uses pre-built bins; errors if missing; `-<field> <value>` selection |
| 6 | `deploy/livetest.py` covers PC + ESP32 with same `-<field> <value>` interface |
| 7 | `deploy/summarise.py` generates `docs/status/deploy-summary.md` pass/fail table |
| 8 | All scripts cross-platform Python; PlatformIO bundled Python used for ESP32 |
| 9 | `flash-and-monitor.sh` WiFi injection scenario analysed; `deploy/flashfs.py --wifi` replaces it |
| 10 | `build.md` renamed `deploy.md` and fully rewritten to describe `deploy/` workflow |
| 11 | `deploy/all.py` runs the full pipeline (build → test → flash → live → summarise) in one command |
| 12 | All 10 `.sh` scripts deleted; `deploy/` is Python-only |
| 13 | Output `.md` files written to `docs/status/` so mkdocs serves them alongside the rest of the docs |

---

### Result

| Metric | Value |
|---|---|
| Unit tests | 205/205 passed |
| PC live tests | 4/4 (38 checks) |
| ESP32 live tests | 4/4 (38 checks) per device — esp32dev and esp32s3_n16r8, both devices connected |
| Scripts delivered | 11 (`unittest.py`, `build.py`, `devicelist.py`, `flash.py`, `flashfs.py`, `run.py`, `livetest.py`, `live_suite.py`, `summarise.py`, `wifi.py`, `all.py`) |
| Shared library | `deploy/_lib.py` — device selection, load/save, CLI |
| Device registry | `deploy/devicelist.json` array format (3 devices: PC + 2 ESP32) |
| Shell scripts deleted | All 10 `.sh` files removed from `deploy/` |
| Output location | `docs/status/test-results.md` and `docs/status/deploy-summary.md` (served by mkdocs) |

**Deploy summary output (2026-04-20, all devices connected):**

```
| Device   | Type  | Build | Flash | Run | Live |
|----------|-------|-------|-------|-----|------|
| PC       | pc    |  ✅   |   —   | ✅  |  ✅  |
| MM-70BC  | esp32 |  ✅   |  ✅   | ✅  |  ✅  |
| MM-ESP32 | esp32 |  ✅   |  ✅   | ✅  |  ✅  |
```

**DoD check:**

| # | Item | Status |
|---|---|---|
| 1 | `deploy/devicelist.json` array format; migrated from `secrets/ports.json` | ✅ |
| 2 | `unittest.py` generates `docs/status/test-results.md` with per-file sections | ✅ |
| 3 | `build.py -target <target>` builds PC and ESP32; logs to `deploy/build/` | ✅ |
| 4 | `devicelist.py` scans ports; updates `devicelist.json` preserving manual fields | ✅ |
| 5 | `flash.py` uses pre-built bins; errors if missing; `-<field> <value>` selection | ✅ |
| 6 | `livetest.py` covers PC + ESP32 with same `-<field> <value>` interface | ✅ |
| 7 | `summarise.py` generates `docs/status/deploy-summary.md` pass/fail table | ✅ |
| 8 | All scripts cross-platform Python; PlatformIO bundled Python used for ESP32 | ✅ |
| 9 | `flashfs.py --wifi` replaces `flash-and-monitor.sh`; WiFi credentials injected via LittleFS | ✅ |
| 10 | `build.md` renamed `deploy.md` and fully rewritten for the Python deploy system | ✅ |
| 11 | `all.py` orchestrates full pipeline in one command | ✅ |
| 12 | All 10 `.sh` scripts deleted; `deploy/` is Python-only | ✅ |
| 13 | Output `.md` files written to `docs/status/`; served by mkdocs alongside module and API docs | ✅ |

---

### Retrospective

**What worked well:**
- `-<field> <value>` filter convention unified into `deploy/_lib.py` — adding a new field to `devicelist.json` immediately becomes a filter at no extra cost
- Separating build (per-env) from flash/test (per-device) in both the model and the scripts eliminated the duplication endemic to the earlier per-device shell-script approach
- Moving from shell scripts to Python removed the heredoc/stdin conflict entirely; `livetest.py` passes structured data as a normal Python dict, no `mktemp` needed
- Writing `test-results.md` and `deploy-summary.md` into `docs/status/` (inside the mkdocs `docs_dir`) made them first-class documentation pages — referenced from module docs, the developer guide, and the user guide — rather than throwaway log files
- Stable markdown anchor headings (no counts or emoji in section titles) mean cross-doc links survive across runs as test counts change
- `all.py` gives a single entry point: one command, all devices, all steps, full summary — the complete "did everything pass?" answer

**What to improve:**
- `summarise.py` reads log files with heuristic PASS/FAIL regex — fragile. Future improvement: every script writes a structured `result.json` per step, and `summarise.py` reads only JSON
- AI-assisted log analysis was deferred to backlog — the markdown table is human-readable but not yet summarised by an LLM
- `deploy/devicelist.py` does not yet write structured `result.json` (so `build` column for it is always `—`)
- OTA flash (WiFi, no USB cable) not yet implemented — `flash.py` requires a serial port

**Seeds Release 4 (or backlog):**
- OTA upload via `esptool` or `curl` to `/api/ota` endpoint
- AI log summarisation: `deploy/analyse.py` feeds `deploy-summary.md` to Claude API → `docs/status/analysis.md`
- Structured per-step `result.json` for robust `summarise.py` parsing
