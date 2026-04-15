# projectMM — Implementation

> This document covers how we *build, test, ship, and run* projectMM. Architectural structure is in [architecture.md](architecture.md); design rationale is in [design.md](design.md).

---

## Project layout and domain types

The source tree separates the domain-agnostic runtime from domain-specific Modules:

```
src/
  core/        # Scheduler, Module base class, platform-agnostic runtime only
  modules/     # All Modules — both system and application
    layer/     # Lights-domain: ProducerLayer, ConsumerLayer, RGB, Channel
    ...        # effects, drivers, previewers, future audio/sensor domains
  platform/    # Platform abstraction layer (PAL)
```

**Strict rule: `src/core/` knows nothing about lights.** Types like `RGB` and `Channel` are lights-domain and live with the Layer module, not in core. In iteration 5 phase 3 these types were placed in `src/core/` as the shortest path to a working double buffer; iteration 7 phase 4 moves them into `src/modules/layer/` as part of the Layer refactor. See [Release 1, Sprint 4 — Retrospective](development/release-01.md#sprint-4-pixel-pipeline) for the rationale and [Layers — ProducerLayer and ConsumerLayer](architecture.md#layers--producerlayer-and-consumerlayer) for the structural view.

A future audio or sensor domain adds its own subdirectory under `src/modules/` (e.g. `src/modules/audio/` with an `AudioLayer` and a sample buffer type). The runtime in `src/core/` does not change.

---

## Build and Cross-compilation

projectMM targets three platforms as peers: PC (Linux/macOS/Windows), Raspberry Pi, and ESP32 (classic, S3, P4).

**Strategy (provisional):**

- A single source tree with platform-specific modules and a shared core.
- Native builds on PC and rPi via CMake (or similar).
- ESP32 builds via either ESP-IDF or PlatformIO — see the open decision below.
- The core runtime compiles and runs on PC without hardware present, so most development and debugging happens on PC.

**Iteration 1 targets PC first.** ESP32 is brought online in iteration 2. PC builds eliminate the flash/reflash cycle and maximize iteration speed during early architecture work.

### First Demo Scope — Walking Skeleton {#first-demo-scope--walking-skeleton}

The smallest runnable demo on PC is:

- **Scheduler** running the hot path.
- **One effect Module** (the producer) — a 2D sine effect that writes RGB values into its channels array each `loop()`. No external library (no FastLED yet); a plain RGB struct analogous to FastLED's `CRGB`.
- **One previewer Module** (the consumer) — reads from the channels array and exposes it to the served frontend, where a **WebGL previewer** in the browser renders the RGB grid live.
- **Web UI** served by the runtime, rendering each Module's name and JSON controls:
  - Effect Module controls: `frequency` slider, `amplitude` slider.
  - Previewer Module controls: `zoom` slider.
- **Hand-off:** the producer's channels array pointer is handed to the consumer, so both sides run in parallel on separate cores/threads with a double buffer between them.

**Effect/layer metadata.** Effects run in layers. Each layer carries its size as metadata — for the walking skeleton, a simple struct with `width` and `height` for a 2D effect. 3D effects and layouts are a confirmed future target but 2D is enough for the skeleton.

**Out of scope for the skeleton:** FastLED, persistence, multiple Modules per side, real LED hardware, 3D layouts, rich module manifests. Anything beyond the skeleton is deferred until the skeleton works.

### CI Matrix

The iteration-4 CI matrix is deliberately small:

- **PC — macOS** (native, for contributor ergonomics)
- **ESP32 — `esp32dev`** build (referred to locally as ESP32-D0)

Linux and Windows PC builds, additional ESP32 variants, and rPi are added later when they start catching regressions the current matrix does not.

### Multi-board CI Hardware Farm {#multi-board-ci}

As the project grows to support ESP32-S3 and ESP32-P4, a local hardware CI farm allows automated build-and-run across multiple physical boards in a single test invocation.

**Planned setup:**
- A **16-port USB hub** with USB-powered ESP32 boards — classic, S3, and P4 variants.
- Each board is identified by a stable serial port mapping (udev rules on Linux, `cu.usbserial-*` on macOS).
- A **`scripts/multi-board-run.sh`** script iterates the known port list, flashes each board, captures serial output, and aggregates results.

**Port discovery and selection (current approach):**

The active port is stored in `.claude/esp32_port` (gitignored — machine-specific). Before running flash or monitor commands, the port is read from this file. To find available ports:

```sh
ls /dev/cu.usbserial-* /dev/ttyUSB* 2>/dev/null
```

For the board farm, this will be extended: a `scripts/detect-ports.sh` script enumerates all connected boards (by USB vendor/product ID or serial descriptor) and writes a `ports.json` file listing each board's port, variant, and a human-readable name. Flash and monitor commands then select from this list by board name or index. The `platformio.ini` `upload_port` / `monitor_port` fields will be superseded by this dynamic selection; they remain as fallbacks for direct PlatformIO CLI use.

**First physical S3 board:** ESP32-S3 N16R8 (16 MB flash, 8 MB PSRAM). The `platformio.ini` will gain a `[env:esp32s3_n16r8]` section when this board is added to the farm.

**Test scope per board:**
1. Build firmware for the target variant (esp32dev, esp32s3, esp32p4 PlatformIO environments)
2. Flash via `pio run --target upload --upload-port <port>`
3. Capture boot output (same serial capture as `flash-and-monitor.sh`)
4. Assert: WiFi connects, health reports are emitted, tick fps is within expected range for that hardware

**Board variants and expected deltas:**

| Board | Flash budget | Heap | Expected tick fps | Notes |
|---|---|---|---|---|
| ESP32 classic (D0) | 1.3 MB app | 320 KB | ~135–170 fps | Budget floor — every feature costed here first |
| ESP32-S3 (N16R8) | up to 16 MB app | 512 KB + 8 MB PSRAM | ~200+ fps | USB-OTG replaces UART flashing; first physical S3 board is N16R8 (16 MB flash, 8 MB PSRAM) |
| ESP32-P4 | 4–8 MB app | 768 KB + PSRAM | ~300+ fps | ESP-IDF 5.x only (pioarduino ≥ 55.03.37); hardware JPEG for preview frames |

**Pick up when:** the USB hub is physically assembled and at least two board variants are available. The `platformio.ini` will gain `[env:esp32s3]` and `[env:esp32p4]` sections at that point. Wiring to CI (GitHub Actions self-hosted runner) follows once the local setup is stable. See [Release 2 Sprint 8](development/release-02.md#sprint-8).

### Hot-path Measurement Harness

Per-Module timings are measured with the cheapest native mechanism on each platform, then converted to the same unit (milliseconds and derived FPS) so the numbers are comparable across platforms:

- **ESP32:** cycle counter before and after `loop()`, divided by `ESP.getCpuFreqMHz() * 1e6` (or the ESP-IDF equivalent) to get seconds.
- **PC / rPi:** `std::chrono::steady_clock` around `loop()`.

The conversion lives in the platform abstraction layer so Modules never see platform-specific timing code. Results are published as part of each Module's state JSON — see [Tick rate and budget](architecture.md#tick-rate-and-budget).

### Desktop Packaging: Electron

[ESP32Devices](https://github.com/ewowi/ESP32Devices) is an Electron + Node.js app that discovers MoonLight devices on the network via UDP. It was quick to set up and is a candidate pattern for a projectMM desktop companion — a host that runs the runtime (or connects to remote instances) and presents the frontend in a native window. Whether Electron is the right choice for the primary PC *runtime* target (as opposed to a companion app) is open: its footprint is much larger than a plain binary, but it gives us cross-OS packaging for free. Evaluated alongside other options in a later cycle.

---

## ESP-IDF vs Arduino Framework

**Status:** open.

**Trade-offs:**

| Factor | ESP-IDF only | Arduino-on-ESP-IDF |
|---|---|---|
| Control | Full access to ESP-IDF features (RTOS, drivers, PSRAM layout) | Limited by Arduino abstractions |
| Library compatibility | Some key libraries (e.g. FastLED) are Arduino-oriented | FastLED and most of the ecosystem work out of the box |
| Build complexity | Higher | Lower |
| Footprint | Smaller baseline | Larger baseline |
| Learning curve | Steeper for new contributors | Familiar to most MCU developers |

**Direction:** favor ESP-IDF, particularly for newer boards (ESP32-P4) where ESP-IDF exposes hardware capabilities not available through the Arduino layer. The key enabler is a **platform abstraction layer** that mediates between Arduino-style calls and ESP-IDF calls on ESP32, and between ESP32, rPi, and PC on the other axis. This keeps Modules portable and lets the underlying framework change without rewriting Module code.

**Criterion:** the decision rests primarily on whether the light driver story works without the Arduino framework. FastLED compatibility is the single biggest question. If we can drive lights cleanly from ESP-IDF (either via a FastLED port, a different library, or our own driver), we prefer ESP-IDF only for footprint and control. Otherwise we accept the Arduino layer.

**Action for a later cycle:** prototype the minimum viable light output driver under pure ESP-IDF and measure.

---

## Platform Abstraction Layer

The platform abstraction layer (PAL) mediates two independent axes:

- **Framework axis (ESP32 only):** ESP-IDF vs Arduino-on-ESP-IDF.
- **Platform axis:** ESP32 vs Raspberry Pi vs PC.

These are kept decoupled so that swapping the ESP32 framework does not touch rPi or PC code, and vice versa.

**Starting reference:** MoonLight's in-progress [`pal.h` / `pal_espidf.cpp`](https://github.com/MoonModules/MoonLight/tree/main/src/MoonBase/utilities). It is a work in progress and needs to be thought through further before it graduates into projectMM.

**Minimal API surface (provisional):**

- GPIO read/write
- High-resolution timers
- Filesystem (read/write/list, LittleFS on ESP32, POSIX elsewhere)
- Network sockets and discovery
- Thread/task creation and pinning
- Light output drivers (GPIO-based and network: Art-NET, DDP, E1.31)

**Hot-path constraint.** The PAL sits on the hot path. It must not add measurable overhead. On ESP32, small wrappers are marked `inline` (or `static inline` in headers) so the compiler eliminates the call; on PC/rPi the cost is negligible and overhead is not a concern. Whether `inline` alone is sufficient on ESP32 is a question for measurement once the first real Module is running on hardware.

**Testing benefit.** The PAL doubles as a testing seam. Platform-specific calls buried inside Module code are hard to test, which in practice tends to produce trivial tests that only check compilation. If those calls go through the PAL, a test implementation of the PAL lets non-trivial tests run on PC without hardware — and tests for the PAL itself can target each platform separately. See [standards-and-guidelines.md](standards-and-guidelines.md#testing) for the non-trivial-test rule.

**Open:** the full PAL API surface, and a clean pattern for declaring platform-specific implementations without leaking `#ifdef` into Modules.

---

## Candidate Third-party Libraries

Libraries currently in use across MoonLight that we may adopt, replace, or drop:

| Library | Used for | Notes |
|---|---|---|
| [FastLED](https://github.com/FastLED/FastLED) | LED / light driving | Arduino-oriented; see ESP-IDF question above |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) | JSON parsing and serialization | Works across Arduino and ESP-IDF; low footprint |
| [ESPAsyncWebServer](https://github.com/me-no-dev/ESPAsyncWebServer) | HTTP/WebSocket server on ESP32 | Well-known but has a history of fragility; alternatives worth evaluating |

**Principle:** any library that pulls a large flash or heap cost must earn its place by measurement, not by familiarity.

---

## HTTP Server and WebSocket {#http-server-and-websocket}

The runtime serves the frontend over HTTP and pushes live state (module timings, control values, pixel data) over WebSocket. Library choice is per-platform:

**ESP32:** [ESPAsyncWebServer](https://github.com/me-no-dev/ESPAsyncWebServer) — the de facto standard for ESP32 HTTP + WebSocket serving; callback-based, handles concurrent connections without blocking the hot path, and well-proven in the MoonLight ecosystem.

**PC / rPi:** [cpp-httplib](https://github.com/yhirose/cpp-httplib) — a single-header C++ HTTP/WebSocket library with no build dependencies. Chosen over Crow for these reasons:

| Criterion | cpp-httplib | Crow |
|---|---|---|
| Distribution | Single header — drop in alongside ArduinoJson | Multi-file source tree, separate build integration |
| WebSocket | Built-in since v0.14 | Requires a separate library or Boost |
| Callback style | Callback-based — close to ESPAsyncWebServer's model | Macro-based routing, different mental model |
| Build deps | None | Boost (optional but common) |
| Complexity | Small API surface, easy to audit | Richer, heavier |

**Principle:** matching callback styles across platforms means HTTP handler code is portable — only the server bootstrap (which library starts the listener) differs behind the PAL. cpp-httplib is fetched via CMake FetchContent; ESPAsyncWebServer is declared in `platformio.ini`.

---

## Frontend Serving {#frontend-serving}

The frontend (HTML/CSS/JS) is **compiled into the binary** on all platforms rather than served from the filesystem. A build step converts `src/frontend/` into a C++ header (`src/frontend/frontend_bundle.h`) containing the content as a string literal or PROGMEM array. The HTTP server handler returns this in-memory bundle on requests to `/`.

**Technology (Sprint 9):** plain HTML/CSS/JS — no framework, no Node.js toolchain, no runtime library in the bundle. The JS reads `GET /api/modules` on page load and renders a flat list of module cards from the returned schema JSON. Alternative frontend technologies (Svelte 5, CDN widget libraries) are parked — see [Backlog — Deferred frontend improvements](development/index.md#deferred-frontend-improvements).

**Layout (Sprint 9):** flat list — modules rendered sequentially, one card per module showing its `name`, `category`, and controls (sliders, selects). No routing, no tab bar. Richer navigation is deferred until the flat list becomes impractical.

**Slider initial values:** populated from the schema `value` field in the `GET /api/modules` response (last-saved value from `state/<id>.json`). Showing the truly live in-memory value requires the WebSocket push path in Sprint 10 and is deferred.

**Why embedded, not filesystem:**
- On ESP32 the LittleFS partition has limited space and may be absent on some variants; flash (PROGMEM) is the natural home for static assets of this kind and the established pattern in the MoonLight ecosystem.
- On PC/rPi, embedding avoids a runtime file path dependency and makes the binary self-contained — no "file not found" failure mode for end users or CI.
- One consistent approach across all platforms minimises PAL surface.

**Tradeoff:** the binary must be rebuilt to update the frontend. This is acceptable while backend and frontend are tightly versioned and the project has no separate release cadence for the UI. Auto-rebuild via CMake `DEPENDS` is deferred — see [Backlog — Deferred frontend improvements](development/index.md#deferred-frontend-improvements).

**Structure:**
- Sources: `src/frontend/index.html`, `src/frontend/app.js`, `src/frontend/style.css`
- Generated: `src/frontend/frontend_bundle.h` (produced by the build step; not committed to git)
- CMake: custom command regenerates the header on explicit `cmake --build` (auto-trigger on source change is deferred)
- PlatformIO: an `extra_script` runs the same generator before each build

---

## Testing

### Levels

1. **Unit tests** — pure logic, run on PC natively. No hardware, no network, no filesystem unless the test provides them.
2. **Integration tests** — multiple Modules, the scheduler, the hot path, the HTTP/WebSocket server. Run on PC as a subprocess. Covers slider responsiveness and WebSocket cold-start behavior. See [Release 2 Sprint 3](development/release-02.md#sprint-3).
3. **Platform tests** — build and smoke-test on each target platform.
4. **Hardware-in-the-loop** — deploy to a real ESP32/rPi, capture serial output, assert health metrics. See [Multi-board CI](#multi-board-ci).

### Test Framework

**[doctest](https://github.com/doctest/doctest)** is the unit/integration test framework. It is a single-header C++ library, compiles on PC, rPi, and ESP32, and is already in use in MoonLight — a known-good fit for our platforms. Tests live next to the code under test and run in CI on every PR (see [CI Matrix](#ci-matrix)).

### Tooling to Evaluate

- **[Wokwi](https://wokwi.com/)** — browser-based ESP32 simulator. Potentially valuable for CI because it runs without physical hardware. Needs investigation: does it simulate enough of the peripherals we care about (RMT for LED driving, WiFi, PSRAM)?
- **WASM build of the core** — compile the platform-abstract core to WASM and run it in CI or in-browser. Gives us ESP32-like timing pressure with better instrumentation. Exploratory.
- **Native test on PC** — the default and the fastest. Every Module should have a PC-native test.
- **Hardware farm** — longer term: a small rack of ESP32 and rPi devices that CI can deploy to and observe (e.g. via a camera pointed at an LED strip, or by reading back state over MQTT).

### Open questions

- Can we automate "the output looks right" for LED output, or does that always need a human eye?
- Does Wokwi cover RMT-based LED output well enough to be part of CI?

---

## CI / CD {#ci--cd}

**Goals:**

- Every PR builds for PC, rPi, and at least one ESP32 variant.
- Every PR runs native tests on PC.
- Simulator-based tests (Wokwi or WASM) run where practical.
- Releases produce installable artifacts for each platform.
- Hardware-in-the-loop runs on a schedule or on opt-in PRs, not every push.

**Platform:** GitHub Actions initially. The repository already lives on GitHub.

**Footprint report.** Every PR produces an automated report of the ESP32 classic flash and heap footprint, so a regression is visible before it matters. Threshold and exact output format are decided in iteration 5 when the first real binary exists.

---

## Installer / Updater {#installer--updater}

**Goal:** a user can install projectMM on their target (PC or MCU) without reading a build guide, and upgrade in place.

- **ESP32:** web-based flasher (similar to [ESP Web Tools](https://esphome.github.io/esp-web-tools/)) and OTA updates from a running instance.
- **Raspberry Pi:** a prebuilt package or an install script.
- **PC:** a standalone binary per OS, optionally bundled with the frontend.

Details deferred to a later cycle. Tracked in the [Backlog](development/index.md#backlog).

---

## Documentation

**Tool:** MkDocs (provisional), aligned with current MoonModules practice.

**Principles:**

- Documentation lives in the repository next to the code it describes.
- Every Module ships with a short doc page that is partly auto-generated from its JSON UI description.
- Architecture, design, and implementation documents (this one, and its siblings) are the entry points for contributors.
- "Read the code to understand the system" is a failure mode, not a plan.

---

## Open Implementation Questions

- **ESP-IDF vs Arduino** — see above.
- **Light output driver under ESP-IDF** — feasibility of FastLED alternative or port.
- **Simulator coverage** — how far can Wokwi/WASM take us?
- **Hardware-in-the-loop** — what does an affordable, reliable setup look like?
- **Installer strategy per platform** — deferred.
- **Release cadence and versioning** — not yet decided.
