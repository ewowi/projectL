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
| Developer tooling gaps vs. agentic harness best practices | Completed in R6 (uv workspace, pre-commit hooks, PAL compile-time enforcement, MCP server) |
| Classic ESP32 memory pressure causing HTTP server crash | Completed in R6S8 (pal::check_alloc + 90 KB reserve; MM-C1BC HTTP crash fixed) |
| Classic ESP32 static RAM / fragmentation headroom still thin | Sprint 5 (LOG_RING_SIZE tuning, WiFi buffer counts, dual check_alloc guard) |
| Ring buffer diagnostics not visible without serial monitor | Sprint 6 (GET /api/log WebSocket streaming + frontend log panel) |

---

## Sprints

| Sprint | Goal |
|--------|------|
| [Sprint 1](#sprint-1) | OTA: `pal::ota_*` + `POST /api/firmware` + `FirmwareUpdateModule` + frontend file picker |
| [Sprint 2](#sprint-2) | Windows build: `#ifdef _WIN32` in WsServer.h and Pal.h; `ws2_32` link; CI job; `.zip` release artifact |
| [Sprint 3](#sprint-3) | ESP32-P4 target: `[env:esp32p4]`, P4 CI job, PSRAM and PPA evaluation |
| [Sprint 4](#sprint-4) | Scenario baseline: first hardware `--update-baseline` run; `"extends"` inheritance; wire into `all.py` |
| [Sprint 5](#sprint-5) | Static RAM hardening: per-device `LOG_RING_SIZE`, WiFi buffer tuning, dual `check_alloc` guard |
| [Sprint 6](#sprint-6) | `GET /api/log` frontend panel: WS push of ring buffer entries; collapsible log UI |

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

## Sprint 5 — Static RAM Hardening for Classic ESP32 {#sprint-5}

> **Scope:** Reduce the permanent `.bss` footprint on esp32dev (no PSRAM) to give module setup more headroom. The 8 KB log ring buffer and WiFi buffer allocation are the two largest tunable levers.

**Identified in:** R6S8 live device analysis (esp32dev free-heap floor ~109 KB, only 19 KB above 90 KB reserve; fragmentation 55%+).

### Planned scope

- Make `LOG_RING_SIZE` a per-device-class compile constant in `platformio.ini`: 4 KB on `esp32dev`, 8 KB on PSRAM boards. Saves 4 KB of static RAM on classic ESP32 with no functional change (ring still holds the most recent N lines).
- Tune WiFi dynamic RX buffer count via `build_flags`: reduce `CONFIG_ESP32_WIFI_DYNAMIC_RX_BUFFER_NUM` from 32 to 16 on `esp32dev`; measure heap delta and verify no packet-drop regression under ArtNet/DDP load.
- Upgrade `pal::check_alloc` to a dual guard: `free_heap_bytes() >= bytes + reserve` AND `max_alloc_bytes() >= bytes`. Surface the failure reason in the log (`"check_alloc: largest block too small"` vs `"check_alloc: reserve violation"`).
- Update MemBoot/MemLive baseline table in docs with post-hardening numbers from MM-C1BC.

---

## Sprint 6 — `GET /api/log` Frontend Panel {#sprint-6}

> **Scope:** Surface the existing ring buffer (R6S2) in the frontend as a live log panel, removing the need for a serial monitor during field debugging.

**Identified in:** R6S2 retrospective ("ring buffer exists; streaming it to the frontend is the obvious next step") and R6 backlog.

### Planned scope

- WebSocket: push new ring buffer entries to connected clients as `{"type":"log","entries":[…]}` messages. Batch entries added since the last WS push (avoid per-line sends at high log rates).
- Frontend: add a collapsible log panel below the module list. Entries are `{ts, level, msg}` rows; `WARN`/`ERROR` rows get a coloured background. Panel auto-scrolls but pauses on manual scroll-up (standard log UX).
- `GET /api/log` already returns the full ring; the new WS push is additive, not a replacement.
- Configurable max displayed lines (default 100) to avoid DOM growth on long-running sessions.

---

## Release 7 Backlog

All items consolidated into the [cross-release backlog](index.md#backlog).
