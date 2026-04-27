# Release 7 — Firmware Delivery, New Platforms, and Developer Tooling

> **Theme:** Release 7 ships the missing pieces for real-world deployment: over-the-air firmware updates, Windows support, ESP32-P4 as a new target, and the developer tooling improvements identified during Release 5 (scenario baselines, agentic harness quality, pre-commit hooks, uv). It also picks up the deferred sprint work from Release 5 that did not fit the virtual/physical pipeline focus.

---

## Release Overview

### What was delivered in Release 5 — build on this

| Strength | Notes |
|----------|-------|
| Virtual/Physical layer split | Effects render in virtual space; layouts own the physical mapping |
| PhysMap | 1:0, 1:1, 1:N pixel mappings; PSRAM-backed on S3 |
| Modifier library | Mirror, Checkerboard, Scroll, Rotate, Tile |
| Non-rectangular layouts | RingLayout, WheelLayout, XmasTreeLayout |
| Memory observability | MemBoot balance sheet per module; MemLive fragmentation warnings at runtime |
| Time observability | Per-second CPU accounting with module hierarchy; REST + WS exposure |
| Scenario benchmarking | Declarative JSON pipelines shared by unit tests and live tests; fps + heap per step |
| Live test suite | 13 tests (smoke / format / behavioral / integration) on PC + ESP32 via REST |
| Deploy pipeline | `all.py` with post-flash mem capture (`--reset`), live tests, and deploy-summary.md |
| 357 unit tests | All passing; smoke / format / behavioral / integration classification |
| Related projects | esp32-hex-starter comparison and concept glossary in developer guide |

### What Release 6 addresses

| Problem | Sprint |
|---------|--------|
| No over-the-air firmware update path | Sprint 1 (OTA) |
| No Windows build or release binary | Sprint 2 (Windows build + CI) |
| ESP32-P4 not yet targeted | Sprint 3 (ESP32-P4 target) |
| Scenario baselines not populated from hardware | Sprint 4 (Scenario baseline + `extends`) |
| Developer tooling gaps vs. agentic harness best practices | Sprint 5 (uv workspace, pre-commit hooks, PAL compile-time enforcement) |
| Classic ESP32 memory pressure causing HTTP server crash | Sprint 6 (Memory hardening for esp32dev) |

---

## Sprints

| Sprint | Goal |
|--------|------|
| [Sprint 1](#sprint-1) | OTA: `pal::ota_*` + `POST /api/firmware` + `FirmwareUpdateModule` + frontend file picker |
| [Sprint 2](#sprint-2) | Windows build: `#ifdef _WIN32` in WsServer.h and Pal.h; `ws2_32` link; CI job; `.zip` release artifact |
| [Sprint 3](#sprint-3) | ESP32-P4 target: `[env:esp32p4]`, P4 CI job, PSRAM and PPA evaluation |
| [Sprint 4](#sprint-4) | Scenario baseline: first hardware `--update-baseline` run; `"extends"` inheritance; wire into `all.py` |
| [Sprint 5](#sprint-5) | Developer tooling: uv workspace for `deploy/`, pre-commit hooks, PAL compile-time boundary enforcement |
| [Sprint 6](#sprint-6) | Memory hardening: root-cause and fix the HTTP server crash on classic ESP32 (frag 60%+, 64KB free) |

---

## Sprint 1 — OTA / FirmwareUpdateModule {#sprint-1}

> **Scope:** Over-the-air firmware update via `POST /api/firmware`. Hardware-in-the-loop verification required on at least one ESP32 device.

**Deferred from:** Release 5 original scope (removed to keep Release 5 focused on virtual/physical pipeline).

### Planned scope

- `pal::ota_begin()`, `pal::ota_write()`, `pal::ota_end()`, `pal::ota_abort()` in `Pal.h` (stub on PC).
- `FirmwareUpdateModule` in `src/modules/system/`: exposes `firmware_url` control (string), triggers download + flash on `POST /api/firmware` with a binary payload.
- Frontend file picker: `<input type="file">` → `POST /api/firmware` with progress bar (WebSocket progress events).
- Partition scheme: requires `min_spiffs.csv` or equivalent dual-OTA layout.
- On PC: stub that writes received bytes to a temp file and prints a success log.
- Tests: mock OTA in-process; live test flashes a known good binary and checks version increments.

### Prerequisites

- ESP32 dual-OTA partition layout confirmed in `platformio.ini`.
- `pal::ota_*` PAL calls designed and reviewed before implementation.

---

## Sprint 2 — Windows Build {#sprint-2}

> **Scope:** projectMM builds and runs as a native Windows binary (CMake + MSVC or MinGW). CI job produces a `.zip` release artifact.

**Deferred from:** Release 5 original scope.

### Planned scope

- `#ifdef _WIN32` guards in `WsServer.h` and `Pal.h` (Winsock2 instead of POSIX sockets).
- `ws2_32` link in `CMakeLists.txt`.
- GitHub Actions CI job on `windows-latest`.
- Release workflow: tag-triggered `.zip` artifact with `projectMM.exe` and a minimal `README.txt`.

---

## Sprint 3 — ESP32-P4 Target {#sprint-3}

> **Scope:** Add `[env:esp32p4]` PlatformIO environment; verify PSRAM init and PPA availability; evaluate PPA-accelerated blending in `DriverLayer`.

**Deferred from:** Release 5 original scope (listed as "rough ideas" sprint).

### Planned scope

- New `[env:esp32p4]` in `platformio.ini` with correct board, flash, and PSRAM flags.
- CI job: ESP32-P4 compile check (no flash in CI).
- PPA evaluation: benchmark `DriverLayer` blend with and without Pixel Processing Accelerator; document results.
- If PPA benefit is significant: `pal::ppa_blend()` abstraction; fall back to software blend on other targets.

---

## Sprint 4 — Scenario Baseline and `extends` {#sprint-4}

> **Scope:** Populate `deploy/test/scenario-baseline.json` from a real ESP32 run; add `"extends"` inheritance to scenario files; wire `--compare-baseline` into `deploy/all.py`.

**Deferred from:** Sprint 10 retrospective seeds.

### Planned scope

- Run `deploy/scenario.py --update-baseline` against MM-70BC (ESP32-S3, 211KB free); commit result.
- Implement `"extends"` key: resolve recursively before executing steps, so variant files only contain their delta steps.
- `deploy/all.py`: after live tests, run `deploy/scenario.py --compare-baseline`; fail the step if any metric regresses more than 20%.
- Add `base-pipeline-64x64.json` and `four-layers.json` stress scenarios.

---

## Sprint 5 — Developer Tooling {#sprint-5}

> **Scope:** Adopt the agentic harness improvements identified in the esp32-hex-starter comparison: uv workspace for Python tooling, pre-commit hooks for C++ and Python, and a compile-time PAL boundary check.

**Identified in:** Release 5 Sprint 10 + esp32-hex-starter related-projects comparison.

### Planned scope

- `pyproject.toml` + `uv.lock` for `deploy/` scripts; `uv sync` replaces manual pip installs.
- `pre-commit` hooks: clang-format, cppcheck, ruff — run locally before push (CI already runs them; pre-commit catches them earlier).
- PAL boundary CI check: compile `src/core/` in isolation (no PAL symbols on include path) to make PAL violations a compile error rather than a review finding.
- Evaluate MCP server wrapping `deploy/build.py`, `deploy/flash.py`, `deploy/livetest.py`.

---

## Sprint 6 — Classic ESP32 Memory Hardening {#sprint-6}

> **Scope:** Root-cause and fix the HTTP server crash on MM-C1BC (esp32dev, no PSRAM, 64KB free after boot, frag 60%+).

**Identified in:** Release 5 / Release 6 preparation (MM-C1BC showed connection refused after startup).

### Planned scope

- Instrument `WsServer` and `AsyncWebServer` allocation at startup; identify the failing allocation.
- Evaluate: pre-allocate the HTTP server buffer at boot before heap fragments (similar to WebSocket pixel buffer fix in Sprint 7).
- Reduce startup allocation order: defer optional subsystems (DeviceDiscovery, WebSocket preview) until after the HTTP server is confirmed listening.
- Add a live test that checks port 80 responds within 10s of boot.
- Target: MM-C1BC serves HTTP reliably with a 16x16 Ripples pipeline loaded.

---

## Release 7 Backlog

Items deferred from Release 5 that do not fit the sprints above:

- **Performance telemetry for PhysMap projection.** Measure once PPA (Sprint 3) is available.
- **FastLED-MM worked example.** Full walkthrough in `library.md`.
- **3D previewer camera presets.** Per-fixture-type defaults.
- **Per-module WebGL preview pane.** Miniature canvas per module card.
- **Modifier: palette remapping.** Map virtual RGB through a palette LUT.
- **Non-rectangular modifiers.** `FoldModifier`, arbitrary permutation via LUT.
- **Persistent crash log in RTC RAM + panic handler hook.** (Deferred from Sprint 8.)
- **Table control type.** (Deferred from original Release 5 scope.)
- **Board presets.** Named fixture configurations (16x16 matrix, xmas tree) as one-click UI presets.
