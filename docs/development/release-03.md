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
| [Sprint 2](#sprint-2) | StatefulModule refactor + frontend polish (card layout, reordering, default reset) + build date |
| [Sprint 3](#sprint-3) | Generic producer/consumer without lights; add lights subclasses |
| [Sprint 4](#sprint-4) | PAL v1 — `pal::millis()`, `pal::micros()`, `pal::log()`, `pal::gpio_write()`; zero `#ifdef ARDUINO` in `src/modules/` |
| [Sprint 5](#sprint-5) | Extend light subclasses: effects, modifiers, layers, drivers; data access pattern |
| [Sprint 6](#sprint-6) | LED mapping using layouts |
| [Sprint 7](#sprint-7) | Add ESP32-P4 support |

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

---

## Sprint 3 — Generic Producer/Consumer + Lights Subclasses {#sprint-3}

### Scope

**Goal:** establish a clean producer/consumer split that is domain-agnostic at the base level, with lights-specific behaviour in subclasses.

**Proposed design:**

- `ProducerModule` — base: owns a typed buffer, exposes `acquireWriteBuffer()` / `publish()`
- `ConsumerModule` — base: snapshots a producer's buffer each tick
- `LightsProducer` : `ProducerModule` — buffer type is `RGB[]`; exposes `width()`, `height()`
- `LightsConsumer` : `ConsumerModule` — reads `RGB[]`; drives output (preview, drivers)

The existing `ProducerLayer` / `ConsumerLayer` become aliases or are refactored into this hierarchy.

**Key question to answer during sprint:** how do subclasses access typed data from the superclass buffer without casting everywhere?

**Definition of Done:**

- Generic `ProducerModule` / `ConsumerModule` compile and pass tests
- `LightsProducer` / `LightsConsumer` replace `ProducerLayer` / `ConsumerLayer`
- Existing `SineEffectModule` and `RipplesEffectModule` work unchanged

---

## Sprint 4 — Platform Abstraction Layer (PAL) v1 {#sprint-4}

### Scope

**Goal:** first formal PAL — a thin layer isolating platform-specific APIs so module code contains no `#ifdef ARDUINO` guards. Lands *before* the four-role base classes (Sprint 5) so those classes are platform-clean from day one.

**Scope for v1 (minimal):**

- `pal::millis()` — millisecond uptime
- `pal::micros()` — microsecond uptime (already `timeMicros()` in `Timing.h`; rename + move)
- `pal::log(const char*)` — print to console / serial
- `pal::gpio_write(pin, val)` — digital output (stub on PC)

Existing `#ifdef ARDUINO` in modules replaced by PAL calls. `Timing.h` and `MemoryStats.h` become PAL headers.

**Definition of Done:**

- Zero `#ifdef ARDUINO` in `src/modules/`; all guards live in `src/pal/`
- All tests pass; PC and ESP32 builds green

---

## Sprint 5 — Effects, Modifiers, Layers, Drivers {#sprint-5}

### Scope

**Goal:** extend the lights subclasses to the full MoonLight four-way split: effects write pixels, modifiers transform them, layers composite them, drivers output them. Built on PAL (Sprint 4) so all new base classes are platform-agnostic.

**Proposed structure:**

- `EffectModule` : `LightsProducer` — writes pixels; subclasses implement `renderPixels()`
- `ModifierModule` : `LightsConsumer` + `LightsProducer` — reads then transforms a buffer
- `LayerModule` — composites N producer buffers into one output buffer
- `DriverModule` : `LightsConsumer` — reads final buffer; sends to hardware or previewer
- `Coord3D` POD introduced here (needed by modifier hooks `modifySize/Position/XYZ`)

Port `SineEffectModule` and `RipplesEffectModule` to `EffectModule`. Port `ConsumerLayer` WS broadcast to `DriverModule`. Define how subclasses share typed pixel data across the hierarchy.

**Definition of Done:**

- Four module roles compile and have unit tests
- `SineEffect` and `RipplesEffect` ported to `EffectModule`
- WebSocket pixel broadcast ported to a `PreviewDriver`

---

## Sprint 6 — LED Mapping via Layouts {#sprint-6}

### Scope

**Goal:** map `(x, y)` 2D coordinates to physical LED indices on a strip. Support serpentine (boustrophedon) and row-major ordering. Target: 16×16 panel.

**Proposed design:**

- `LayoutModule` : `ModifierModule` — takes an `EffectModule` buffer (logical 2D), remaps to a `DriverModule` buffer (physical 1D strip order)
- First layout: `PanelLayout` — width × height, with serpentine flag and rotation (0/90/180/270°)
- All coordinates are `(x, y, z)` from day one; z=0 for 2D
- `addLight(Coord3D)` / `nextPin()` / `requestMappings()` layout primitives

**Definition of Done:**

- `PanelLayout(16, 16, serpentine=true)` produces correct strip order; unit test compares known pixel positions
- SineEffect visible on a physical 16×16 panel via the layout + driver chain

---

## Sprint 7 — ESP32-P4 Support {#sprint-7}

### Scope

**Goal:** add `[env:esp32p4]` to PlatformIO. ESP32-P4 has no WiFi/BT on-chip; network goes through an ESP32-C6 companion. Slots into the PAL + four-role architecture from Sprints 4–5; platform-specific code lives entirely in `src/pal/`.

**Key differences from S3:**

- Bootloader offset: `0x2000` (already handled in `flash-and-monitor.sh`)
- No onboard WiFi — network module falls back gracefully; AP/STA disabled in PC-style build
- Larger RAM/flash budgets — revisit PSRAM allocation strategy

**Definition of Done:**

- `esp32p4` env compiles cleanly; CI green
- Boot log shows correct chip ID; WiFi modules show "not available" rather than crashing
