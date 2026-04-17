# Release 3 — Pixel Pipeline Foundations

> **Theme:** Release 1 + 2 built the core runtime (module lifecycle, state persistence, dynamic add/remove, parent-child hierarchy, HTTP/WebSocket, dynamic JSON UI, WiFi STA/AP, Ethernet, multi-core). Release 3 starts rebuilding MoonLight's pixel pipeline on top of that foundation — the minimum viable LED controller: test harness → pin config → one driver → 2D layout on a 16×16 panel → first effect → real LEDs lighting up on ESP32-S3-N16R8.

---

## Release Overview

| Gap | Addressed by |
|---|---|
| No end-user test+flash+monitor script; preview pipeline unvalidated; ESP32-S3-N16R8 not supported | Sprint 1 (Test scripts + S3-N16R8 + preview validation) |
| No formal pin-assignment system — LED/button/sensor pins hardcoded per sketch | Sprint 2 (IO Module v1) |
| Each board variant needs its pin map rewritten | Sprint 3 (Board Presets + S3-N16R8 preset) |
| `ProducerLayer`/`ConsumerLayer` from R1 is a demo, not a real pixel output path | Sprint 4 (PhysicalLayer, 3D-ready) |
| No mapping from (x,y,z) coordinates to LED indexes | Sprint 5 (VirtualLayer + mapping) |
| No 2D layout module; 16×16 panel can't be driven | Sprint 6 (LayoutPanel, serpentine) |
| No real LED driver — only an on-screen previewer | Sprint 7 (FastLED driver) |
| Effects are ad-hoc; no shared effect framework | Sprint 8 (Effect framework + first 2D effects) |
| No global brightness / on-off / color tint | Sprint 9 (Lights Control) |
| Writing a module takes too many required overrides; hot path not tuned | Sprint 10 (module simplification + 500 FPS tuning + end-to-end demo) |

**Out of scope for Release 3** (deferred): 3D *effects* and 3D *layouts* (R5), but all framework code is **3D-ready from day one** — coordinates are `(x, y, z)` everywhere, layout modules just emit `z=0` for now. Modifiers (R5), parallel drivers (R6), network protocols beyond R2's HTTP/WS (R7), audio (R8), DMX (R9), operator UX polish (R10).

**Key design decisions** (locked in during planning):

- **Unified `StatefulModule` base.** MoonLight's Effect/Modifier/Layout/Driver are separate node types; projectMM keeps one base class and uses a `category` field for UI grouping.
- **Keep `ProducerLayer`/`ConsumerLayer` naming through R4.** Revisit in R5 if multi-layer compositing outgrows the model.
- **Dual-core split.** Effects on Core 0, drivers on Core 1 — wired on R2 Sprint 4's `xTaskCreatePinnedToCore` infrastructure.
- **Start with 2D.** Primary target is a 16×16 panel. Code is 3D-ready (`(x,y,z)` coordinates everywhere) so R5 can add 3D layouts without refactoring the pipeline.
- **Primary hardware target: ESP32-S3-N16R8.** Classic ESP32 kept compiling throughout; PC build remains the default development loop.
- **Performance target: 500 FPS** for a trivial 2D effect (`SolidEffectModule` on `LayoutPanel(16×16)`) on ESP32-S3-N16R8, with compositing + LightsControl applied but driver output skipped (tight hot-path measurement).

---

## Sprint 1 — Test Scripts + ESP32-S3-N16R8 + Preview Pipeline Validation {#sprint-1}

### Scope

**Goal:** give an end user one command to build, test, flash, and watch; get the ESP32-S3-N16R8 board building and running; prove the existing effect-preview pipeline end-to-end by watching a sine wave render in the browser.

**Part A — End-user test scripts.** Three scripts in `scripts/`:

- `test.sh` — full cycle: `cmake` build PC → run unit tests → compile ESP32-S3-N16R8 → (optional) flash + monitor. Args: `--target pc|esp32|all`, `--flash`, `--port <dev>`. Captures output to `build-logs/test-<target>-<timestamp>.log`.
- `flash-and-monitor.sh` — existing, extended to accept `--board <env>` (so `esp32s3_n16r8` becomes an option alongside the current default).
- `monitor-check.py` — reads serial output for N seconds after flash; asserts expected milestones appear (`projectMM hello`, HTTP and WS ready, at least one module registered). Exits non-zero if a milestone is missing within the timeout.

All three are idempotent and have `--help`.

**Part B — ESP32-S3-N16R8 PlatformIO environment.** Add `[env:esp32s3_n16r8]` to `platformio.ini`:

- Board: `esp32-s3-devkitc-1` base with custom partition table sized for 16 MB flash
- PSRAM: `-DBOARD_HAS_PSRAM`, `-mfix-esp32-psram-cache-issue` if needed, OCT mode for 8 MB PSRAM
- Partition CSV in `partitions/esp32s3_n16r8.csv` (app 8 MB, OTA 8 MB, SPIFFS/LittleFS remainder)

Verify: PlatformIO build succeeds, flash + boot reads `projectMM hello`, HTTP at `http://<board>/` reachable, WebSocket at port 81 receives state pushes.

**Part C — Serial monitor success criteria.** `monitor-check.py` asserts (order-free, each with a timeout):

1. `projectMM hello` within 2 s of reset
2. `Scheduler setup complete` within 5 s
3. `HTTP listening on :80` within 5 s
4. `WS listening on :81` within 5 s
5. At least one module visible in `GET /api/modules` within 8 s

**Part D — Preview pipeline validation.** This sprint leaves R1/R2's `SineEffectModule` + `ProducerLayer` + `ConsumerLayer` + `PreviewModule` pipeline untouched, but validates it end-to-end on both PC and ESP32-S3-N16R8:

- PC: `test.sh --target pc` boots the runtime; open `http://localhost/`; a smooth animated sine wave visible in the WebGL previewer at ≥ 50 FPS.
- ESP32-S3-N16R8: same, against `http://<board>/`.
- A new `tests/test_preview_e2e.cpp` asserts the `PreviewModule` is producing non-zero, time-varying pixel frames when the pipeline runs for 50 ticks.

**Definition of Done:**

- `scripts/test.sh --target all` green on a clean checkout (PC + ESP32-S3-N16R8 compile, tests pass)
- `scripts/flash-and-monitor.sh --board esp32s3_n16r8` successfully flashes and captures expected monitor output
- `scripts/monitor-check.py` exits 0 after a clean flash; exits non-zero when a milestone is deliberately removed from a test build
- Smooth sine wave visible in browser previewer on both PC and ESP32-S3-N16R8
- `tests/test_preview_e2e.cpp` passes

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 2 — IO Module v1 {#sprint-2}

### Scope

**Goal:** introduce a first-class pin-assignment system so every other hardware-facing module can declare which GPIO it uses, without hardcoding pin numbers in the module source.

**Part A — `IoModule`.** Central `StatefulModule` that owns pin-type descriptors. Subset of MoonLight's full pin table — just what R3 needs:

- `led_data` — digital data pin for addressable LED strips
- `onboard_led` — the board's built-in status LED
- `button` — momentary, active-low, debounced
- `sensor_generic` — placeholder for future PIR/temperature/etc.

Each entry: pin number, assigned type, consumer module ID (optional), and a `modded` flag that prevents board-preset overwrite after user edits.

**Part B — Pin-claim API.** Other modules request a pin during `setup()`:

```cpp
int dataPin = io->claim("led_data", /*consumer=*/id());
if (dataPin < 0) { /* report + disable */ }
```

Returns `-1` if the pin is unavailable; the requesting module logs a clear error and disables itself rather than crashing.

**Part C — `maxPower` envelope.** Global budget (0–500 W, default 10 W) as a `LightsControlModule` input (module arrives in Sprint 9); drivers in later releases clamp brightness to stay inside it. Stubbed in R3.

**Definition of Done:**

- `IoModule` registered; pins visible and editable from the UI
- Pin claims succeed/fail deterministically; unit test covers double-claim + unknown-type
- `maxPower` control persists; downstream modules can read it but clamping is stubbed (real enforcement in R6 Sprint 6)

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 3 — Board Presets + ESP32-S3-N16R8 Preset {#sprint-3}

### Scope

**Goal:** one click in the UI ("Board: ESP32-S3-N16R8") fills `IoModule` with the right default pin assignments.

**Part A — Preset format.** JSON blob with board name, chip family, PlatformIO env name, and default pin-type assignments. Stored in `docs/boards/*.json`, bundled into `frontend_bundle.h`.

**Part B — Initial board presets.**

- `generic_esp32.json` — classic ESP32, one `led_data` pin (GPIO 2), button on GPIO 0
- `esp32_s3_devkit.json` — ESP32-S3 DevKit (non-PSRAM), `led_data` on GPIO 48 (onboard WS2812), button on GPIO 0
- `esp32_s3_n16r8.json` — **primary R3 target** — ESP32-S3-N16R8, `led_data` on GPIO 16 (common external strip pin), onboard WS2812 on GPIO 48, button on GPIO 0, PSRAM available flag set

**Part C — Preset application.** `POST /api/board` with a preset ID applies it; `modded` pins are preserved, the rest are overwritten. UI shows a confirmation before overwriting user edits.

**Part D — Board detection hint.** `SystemStatusModule` already reports chip model; if it matches a preset's chip family and the current `IoModule` state is all defaults, suggest the matching preset in the UI.

**Definition of Done:**

- Picking `esp32_s3_n16r8` from the UI populates `IoModule` correctly
- `modded` pins survive preset changes; unit test covers merge behavior
- All three preset files validate against a JSON schema checked in `tests/test_io.cpp`
- Preset suggestion logic verified with a unit test

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 4 — PhysicalLayer + channelsD Buffer (3D-Ready) {#sprint-4}

### Scope

**Goal:** establish the hardware-side pixel buffer that drivers read from, running on Core 1. Built 3D-ready: the buffer doesn't know or care about dimensionality; it's a flat byte array sized by lightCount.

**Part A — `PhysicalLayer`.** A `StatefulModule` that owns `channelsD` — a flat `uint8_t[]` sized by `lightCount × channelsPerLight` (3 for RGB, 4 for RGBW). Allocated lazily on first layout build. No effects run here — this is the composition target.

**Part B — Core 1 driver task.** Using R2 Sprint 4's `xTaskCreatePinnedToCore`, the driver loop runs on Core 1 at 50 Hz minimum (aim much higher — the hot-path is fully freed up for effects-side work). Reads `channelsD`, hands it to whatever driver module is active (none yet — logs "would write N bytes" this sprint).

**Part C — Buffer-swap protocol.** `channelsDFreeSemaphore` (counting, capacity 1) synchronizes effect→driver handoff. Producer signals; driver waits; 10 µs critical section. Matches MoonLight's dual-core pattern.

**Part D — 3D-ready bounds.** `PhysicalLayer` holds a `Bounds3D { uint16_t maxX, maxY, maxZ; }` populated by the active layout. For 2D layouts it's `(W, H, 1)`; for 3D (R5) it's `(W, H, D)`. Downstream code branches on dimensionality but the data type is the same.

**Definition of Done:**

- `PhysicalLayer` registered as a permanent module (singleton, can't be removed)
- Core 1 task starts with the scheduler, logs buffer size and bounds
- `channelsDFreeSemaphore` round-trip ≤ 20 µs average on ESP32-S3-N16R8, no priority-inversion warnings
- Bounds3D propagates correctly from a 16×16×1 test layout

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 5 — VirtualLayer + Mapping Table {#sprint-5}

### Scope

**Goal:** every effect writes to a `VirtualLayer`; a mapping table translates virtual `(x, y, z)` coordinates to physical channel indexes.

**Part A — `VirtualLayer`.** Child of `PhysicalLayer`. Owns a `mappingTable` (flat `uint32_t[]` mapping flat index `z*W*H + y*W + x` → physical channel offset, or a sentinel for "no LED at this cell"). For R3, the virtual and physical share the same buffer (single-layer case); real layer compositing lands in R4.

**Part B — `setPixel(x, y, z, rgb)`** API. Resolves `(x, y, z)` → flat index → mapping table lookup → writes three bytes into `channelsD`. Bounds-checked; out-of-range writes are silently dropped (no allocation, no exception). 2D effects just pass `z=0`; the API is unchanged.

**Part C — Lazy doubling allocation.** Mapping table grows by doubling on `addLight()` calls; trimmed on `onLayoutPost()`. Keeps memory bounded while scaling on PSRAM.

**Part D — Cheap flat-to-xyz iterator.** `forEachLight([](uint16_t x, uint16_t y, uint16_t z, uint32_t physIdx){…})` for effects that want to iterate the whole volume without per-pixel bounds checks.

**Definition of Done:**

- `VirtualLayer` instantiable as a child of `PhysicalLayer`
- `setPixel` writes verified in unit test (PC-only, in-memory `channelsD`)
- Mapping table grow + trim covered by test (allocate 256, 1024, 16384 lights)
- `forEachLight` callback invoked exactly `lightCount` times with in-bounds coordinates

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 6 — 2D Panel Layout (Serpentine) {#sprint-6}

### Scope

**Goal:** one concrete `Layout` module that populates the mapping table for the primary R3 target — a 16×16 WS2812 panel with serpentine wiring. A trivial 1D fallback comes for free.

**Part A — `LayoutPanel`.** Controls: `width`, `height`, `snakeX` (bool, odd rows reverse), `snakeY` (bool, odd columns reverse). Calls `addLight(x, y, 0)` for each cell in wiring order. Default: `width=16, height=16, snakeX=true, snakeY=false` — the common 16×16 panel wiring.

**Part B — 1D special case.** `LayoutPanel(width=N, height=1)` is the 1D row case. Documented as the recommended way to drive a strip; no separate `LayoutSingleRow` module.

**Part C — Layout-rebuild flow.** On any layout-parameter change, the mapping table rebuilds atomically (build in a scratch buffer, swap pointers under the `channelsDFreeSemaphore`). Effect output stays consistent — no flicker during reconfig.

**Part D — Preview update.** `PreviewModule` reads the bounds from `PhysicalLayer`; the WebGL previewer auto-sizes. A 16×16 panel renders as a 16×16 grid.

**Definition of Done:**

- `LayoutPanel(16, 16, snakeX=true)` produces a 256-pixel mapping with correct serpentine order (unit test walks the mapping table and asserts every (x,y) maps to the expected physical index)
- 1D case: `LayoutPanel(100, 1)` produces a 100-pixel linear mapping
- Reconfig-during-runtime test: swap from 16×16 → 8×8 → 32×16 with effects running; no crashes, no stale reads
- Previewer auto-sizes when layout dimensions change

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 7 — FastLED Driver (WS2812) {#sprint-7}

### Scope

**Goal:** the first driver module that actually drives real LEDs. PC builds stub it (write to a log file for simulation).

**Part A — `FastLedDriverModule`.** ESP32-only (`#ifdef ARDUINO`); Arduino framework. Claims an `led_data` pin from `IoModule`; configures `FastLED.addLeds<WS2812B, PIN, GRB>(channelsD_as_CRGB*, lightCount)` in `setup()`. `loop()` calls `FastLED.show()` from the Core 1 driver task.

**Part B — PC stub.** Writes each frame to `build-logs/leds.bin` (binary dump) so the PC build still validates the pipeline end-to-end without hardware.

**Part C — Color order + chip variant.** Config: `chip` (`WS2812`, `SK6812`, `WS2815`), `color_order` (`RGB`, `GRB`, `BGR`). Default `WS2812` + `GRB` matches common strips and the 16×16 panel.

**Part D — Primary target validation.** On ESP32-S3-N16R8 with a 16×16 WS2812 panel wired to the pin claimed by `esp32_s3_n16r8` preset: `SolidEffectModule(red)` (from Sprint 8) lights the full panel red.

**Definition of Done:**

- `FastLedDriverModule` wired; panel lights on primary target
- PC build writes `leds.bin`; test asserts file contents match expected
- Footprint delta: FastLED adds ≤ 120 KB flash, ≤ 2 KB RAM baseline

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 8 — Effect Framework + First Effects {#sprint-8}

### Scope

**Goal:** a re-usable pattern for effects — and three concrete 2D effects, primary target being the 16×16 panel.

**Part A — `EffectModule` conventions.** Not a new base class; a documented pattern for modules that write to a `VirtualLayer`. Standard inputs: `layer` (parent `VirtualLayer` ID, via parent-child wiring). Standard controls: `speed`, `intensity`.

**Part B — `SolidEffectModule`.** Single color across all lights. Controls: `r`, `g`, `b` (uint8_t 0–255). Simplest possible effect, used as the hot-path benchmark baseline in Sprint 10.

**Part C — `RainbowEffectModule` (2D).** Hue cycles across the panel — uses `(x, y)` to compute hue so the rainbow can be horizontal, vertical, or diagonal. Controls: `speed`, `density_x`, `density_y`.

**Part D — `SineEffectModule` (2D).** Ported from R1 — now writes through `layer->setPixel(x, y, z, rgb)` instead of its own private buffer. 2D variant modulates brightness by `sin(x * freq_x + t) * sin(y * freq_y + t * phase)`. Previewer shows smooth undulating pattern.

**Part E — Effect authoring minimums.** Each of these effects should be < 80 lines of C++ total (header + impl + registration) — sets the bar for Sprint 10's simplification audit.

**Definition of Done:**

- All three effects registered; each spawnable as a child of `VirtualLayer`
- `SolidEffectModule` drives verified color on the 16×16 panel (visual + `leds.bin` test on PC)
- `RainbowEffectModule` produces the expected 2D gradient — unit test asserts corner hues
- `SineEffectModule` produces a visibly smooth, time-varying sine pattern on the panel and in the browser previewer
- Each effect ≤ 80 LoC — if larger, flag the reason

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 9 — Lights Control Module {#sprint-9}

### Scope

**Goal:** one global control surface for on/off, brightness, and color tint — applied after all effects, before the driver.

**Part A — `LightsControlModule`.** Permanent singleton (`isPermanent() = true`). Controls:

- `on` (bool, default true)
- `brightness` (uint8_t 0–255, default 51 = 20%)
- `r_scale`, `g_scale`, `b_scale` (uint8_t 0–255, default 255 = passthrough)
- `bpm` (uint8_t, default 60) — broadcast only, consumed by effects in later releases
- `intensity` (uint8_t, default 128) — broadcast only

**Part B — Apply stage.** After effects run, before `FastLED.show()`: multiply each channel by `brightness × rgb_scale / 255²`. If `on == false`, zero the buffer. Lives in `PhysicalLayer::apply()`.

**Part C — `maxPower` stub.** Reads `IoModule::maxPower`; logs a warning if the per-frame estimated power exceeds it. Real clamping deferred to R6 Sprint 6.

**Definition of Done:**

- `LightsControlModule` auto-created on first boot (parallel to `NetworkModule` auto-create in `main.cpp`)
- `brightness=0` produces black; `on=false` produces black; both via UI slider
- RGB scale test: `SolidEffectModule(255,255,255)` with `r_scale=255, g_scale=0, b_scale=0` gives pure red on LEDs and in the preview

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 10 — Module Simplification + 500 FPS Performance Tuning + End-to-End Demo {#sprint-10}

### Scope

**Goal:** three things in one closing sprint — trim the boilerplate a new module must write; tune the hot path so a trivial effect runs > 500 FPS on ESP32-S3-N16R8; capture a reproducible end-to-end demo.

**Part A — Module simplification audit.** Walk `StatefulModule.h` and list every virtual / required override. For each, classify:

- **Must override** — module can't function without it
- **Should override for a useful module** — most modules need it
- **Rarely needed / can default** — move to optional path or provide a sensible default

Refactor so a minimal module (effect, layout, or driver) needs only 3–4 overrides: `name()`, `setup()`, `loop()`, and optionally `category()`. Everything else gets a default in the base class. Ensure all R3 modules still compile and behave identically after the refactor.

Deliverable: a "Writing a module in 40 lines" section in `docs/developer-guide/standards.md` (short form — the full tutorial is backlogged as Developer Onboarding).

**Part B — Hot-path profiling.** On ESP32-S3-N16R8, target the tightest realistic case: `SolidEffectModule` → `VirtualLayer(16×16)` → `PhysicalLayer::apply()` (LightsControl applied) → **driver `show()` skipped** (isolates the pipeline from LED output). Measure FPS with and without each stage:

- `SolidEffect` alone: expect > 2000 FPS
- + `LightsControl` apply: expect > 1500 FPS
- + full composite path: expect > **500 FPS** (the sprint's target)

Add per-stage timings to `Scheduler::printTimings()`. If below target, profile with `esp_timer_get_time()` at each stage boundary and identify the hot spot.

**Part C — No-allocations assertion.** Re-verify the R1 rule: no heap allocation in `loop()`. Wire a heap-watcher that fails the tight-loop test if heap delta is non-zero over 1000 ticks.

**Part D — End-to-end demo on ESP32-S3-N16R8 + 16×16 panel.** Default board preset + `LayoutPanel(16, 16, snakeX=true)` + `SineEffectModule` + `FastLedDriverModule`. Runs from a cold flash with zero manual config; `scripts/monitor-check.py` asserts all milestones. Photo or GIF of the result in `docs/user-guide/first-demo.md`.

**Definition of Done:**

- Minimal module requires ≤ 4 overrides (verified with a 40-LoC example committed to `docs/developer-guide/standards.md` — not to `src/`)
- `SolidEffectModule` + full composite path runs ≥ 500 FPS on ESP32-S3-N16R8 (timings captured, published in Result)
- Heap-delta-per-tick = 0 over 1000 ticks on PC and ESP32-S3-N16R8
- Cold-flash demo on ESP32-S3-N16R8 → sine wave on 16×16 panel, no config steps, monitor-check green
- R3 test count, fps, RAM %, flash % captured in Result table; all six planning decisions (unified base, naming, dual-core, 2D-first 3D-ready, S3-N16R8 primary, 500 FPS target) validated or explicitly revisited in the Retrospective

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Release 3 Backlog

- **Developer onboarding (add-a-module guide, scaffold script, development-process doc).** Originally Sprint 1; deferred in favor of end-user test scripts + preview validation. The simplification audit in Sprint 10 ships a 40-LoC minimal-module example, which reduces urgency. *Pick up when external contributor activity justifies the full guide.*
- **Memory footprint and hot-path audit.** (seed from R2 S7) — pick up at the start of any sprint that touches `ModuleManager` or `PhysicalLayer`.
- **ModuleManager rename → ModuleFactory / ModuleRegistry.** (seed from R2 S7) — pick up alongside the memory audit.
- **Reboot button control type.** Button-type control on `SystemStatusModule`. Deferred from the original R3 plan; pick up after the first LED demo so it's useful for field reconfig.
- **Implicit parent injection via `setInput`.** When child `parent_id` matches a parent with a canonical output, skip the `inputs` spec. Pick up when user friction is confirmed.
- **Multi-board CI.** Deferred to Release 6 Sprint 5 when the ESP32-S3 parallel driver requires a second silicon variant in CI.
- **Test visibility (CI summary + docs site + frontend panel).** Deferred to Release 10 Sprint 9 where it fits the operator-UX theme.
- **Live Scripts (ESPLiveScript, `.sc` compiler).** Deferred to Release 8 Sprints 8–10.
- **Encryption of sensitive state at rest.** Pick up when security requirements are clearer.
