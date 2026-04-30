# Release 7 — Firmware Delivery, New Platforms, and Developer Tooling

> **Theme:** Release 7 ships the missing pieces for real-world deployment: over-the-air firmware updates, Windows support, and the developer tooling improvements identified during Release 5 (scenario baselines, agentic harness quality, pre-commit hooks, uv). It also picks up the deferred sprint work from Release 5 that did not fit the virtual/physical pipeline focus.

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
| No over-the-air firmware update path | Sprint 1 (FirmwareUpdateModule: file + GitHub) |
| No firmware assets on GitHub releases / no nightly build | Sprint 2 (CI release pipeline) |
| No Windows build or release binary | Sprint 3 (Windows build + CI) |
| Scenario baselines not populated from hardware | Sprint 5 (Scenario baseline + `extends`) |
| Developer tooling gaps vs. agentic harness best practices | Completed in R6 (uv workspace, pre-commit hooks, PAL compile-time enforcement, MCP server) |
| Classic ESP32 memory pressure causing HTTP server crash | Completed in R6S8 (pal::check_alloc + 90 KB reserve; MM-C1BC HTTP crash fixed) |
| Classic ESP32 static RAM / fragmentation headroom still thin | Sprint 5 (LOG_RING_SIZE tuning, WiFi buffer counts, dual check_alloc guard) |
| Ring buffer diagnostics not visible without serial monitor | Sprint 6 (GET /api/log WebSocket streaming + frontend log panel) |

---

## Sprints

| Sprint | Goal |
|--------|------|
| [Sprint 1](#sprint-1) | FirmwareUpdateModule: OTA PAL + file upload + GitHub releases UI + env in SystemStatus |
| [Sprint 2](#sprint-2) | CI release pipeline: firmware assets on tagged releases + nightly pre-release build |
| [Sprint 3](#sprint-3) | Windows build: `#ifdef _WIN32` in WsServer.h and Pal.h; `ws2_32` link; CI job; `.zip` artifact |
| [Sprint 5](#sprint-5) | Scenario baseline: first hardware `--update-baseline` run; `"extends"` inheritance; wire into `all.py` |
| [Sprint 6](#sprint-6) | Static RAM hardening: `LOG_RING_SIZE` 4 KB on all devices, WiFi buffer tuning, dual `check_alloc` guard |
| [Sprint 7](#sprint-7) | `GET /api/log` frontend panel: WS push of ring buffer entries; collapsible log UI |
| [Sprint 8](#sprint-8) | Heap safety: per-module `controlAllocBytes` hook, HTTP OOM catch, live-test correctness, FirmwareUpdateModule docs, remove `isPermanent()` |
| [Sprint 9](#sprint-9) | `select` control type: `addControl(..., "select")` + `addControlValue()` for dropdown options; backend index storage; frontend `<select>` rendering |

---

## Sprint 1 — FirmwareUpdateModule {#sprint-1}

> **Scope:** Full over-the-air firmware update: PAL plumbing, a `POST /api/firmware` endpoint, and a `FirmwareUpdateModule` that supports both a local file upload and one-click flashing from GitHub releases. The GitHub releases path fetches the public releases API in the browser, matches assets to the current device environment, and streams the binary to the device — no internet access required on the ESP32 itself.

**Deferred from:** Release 5 original scope.

### Planned scope

**PAL and endpoint:**

- `pal::ota_begin()`, `pal::ota_write(buf, len)`, `pal::ota_end()`, `pal::ota_abort()` in `Pal.h`. On ESP32: wraps `esp_ota_*`. On PC: writes received bytes to a temp file and prints a log line.
- `POST /api/firmware` (multipart or chunked binary body): streams bytes through `pal::ota_write`, calls `pal::ota_end()` on completion, triggers reboot. Returns `{"ok":true}` or `{"error":"..."}`.
- Partition scheme: dual-OTA layout (`partitions/esp32dev-ota.csv`, `partitions/esp32s3-ota.csv`) so a running image can be updated without erasing LittleFS.

**SystemStatus — env field:**

- Add `"env": BUILD_TARGET` to `GET /api/system` response and to `SystemStatus::healthReport()`. `BUILD_TARGET` is already a compile-time define (`esp32dev`, `esp32s3_n16r8`, `PC`, …). This field is what the update UI uses to match GitHub release assets to the current device.

**FirmwareUpdateModule:**

- Registered in `ModuleRegistrations.cpp`; `isPermanent() = true`.
- Exposes an `"update_status"` display control (idle / downloading / flashing X% / done / error) updated via `disableSelf()` is NOT used here; the module stays alive through the update.
- WebSocket push: progress events `{"type":"ota","pct":42}` every ~5% so the frontend can update a progress bar without polling.

**Frontend — two update paths in one card:**

- **File upload tab:** `<input type="file" accept=".bin">` → reads file as `ArrayBuffer` → `POST /api/firmware` with `Content-Type: application/octet-stream`. Shows a progress bar driven by `XMLHttpRequest.upload.onprogress`.
- **GitHub releases tab:** on open, browser JS calls `https://api.github.com/repos/ewowi/projectMM/releases?per_page=5` directly (public API, no auth, no device internet required). For each release shows: tag name, release title, date, pre-release badge. Downloads the asset matching `projectMM-{env}.bin` (where `env` comes from `GET /api/system`). Streams the downloaded `ArrayBuffer` to `POST /api/firmware`. Shows the same progress bar. If no matching asset exists for a release, that release is greyed out.
- Maximum 5 releases shown; controlled by the `per_page` query parameter.
- Error handling: network failure fetching GitHub API shows "GitHub unreachable — use file upload"; missing asset shows "No firmware for {env} in this release".

**Tests:**

- Unit test: `pal::ota_*` PC stub writes bytes correctly and returns success.
- Unit test: `POST /api/firmware` with a 1 KB payload calls `ota_write` N times and `ota_end` once.
- Live test: flash a known-good binary via `POST /api/firmware`; assert version field in `GET /api/system` matches expected value after reboot.

### Definition of Done

- [x] `pal::ota_begin/write/end/abort` implemented in `Pal.h` (ESP32 wraps `esp_ota_*`; PC stubs return true and print)
- [x] `OtaHandle` type alias: `esp_ota_handle_t` on ESP32, `int` on PC
- [x] `POST /api/firmware` using `onPostBinary` (no body buffering; chunks stream directly to `pal::ota_write`)
- [x] `onPostBinary` added to `HttpServer.h` (ESP32: upload/body callback; PC: buffers once, calls chunk handler)
- [x] `OtaState.h` inline globals (`g_otaStatus`, `g_otaPct`, `g_otaHandle`) shared between AppRoutes and module
- [x] `FirmwareUpdateModule` registered in `CoreRegistrations.cpp`
- [x] `FirmwareUpdateModule` auto-created by `ensureInfraModules` on first boot (embedded only); not permanent — boot guard is the safety net
- [x] `"env": BUILD_TARGET` added to `GET /api/system` via `SystemStatus::fillSystemJson`
- [x] Frontend: File Upload tab in FirmwareUpdateModule card (file picker + XHR progress bar)
- [x] Frontend: GitHub Releases tab (fetches public API, 1 hr sessionStorage cache, matches `projectMM-{env}.bin`)
- [x] Frontend: Version badge in status bar when newer non-prerelease GitHub release has a matching asset
- [x] `flash_chip_mode()` and `psram_mode()` PAL functions added; wired into `SystemStatus` controls and `fillSystemJson` (psram_mode inside `totalPsramKb_ > 0` guard)
- [x] Light mode fix: `#preview-section` gets `background: #f5f5fa` override so sticky bar blends with body in day mode
- [x] 11 new unit tests (pal::ota_* stubs, OtaState globals, FirmwareUpdateModule lifecycle); 375/375 pass
- [x] PC live test: PASS; ESP32 live tests: MM-70BC PASS, MM-ESP32 PASS
- [x] esp32dev and esp32s3_n16r8 build successfully

### Result

| Metric | Value |
|--------|-------|
| Unit tests | 375/375 pass (11 new) |
| PC live tests | 13/13 PASS |
| ESP32 live tests | MM-70BC PASS, MM-ESP32 PASS |
| esp32dev build | SUCCESS (~1.16 MB) |
| esp32s3_n16r8 build | SUCCESS (~1.16 MB) |
| `POST /api/firmware` | Returns `{"ok":true}` (PC stub); streams via body callback on ESP32 |
| Version badge | Shown when GitHub latest release tag newer than `firmware_version` and has matching `.bin` |
| `flash_chip_mode` / `psram_mode` | PAL functions + SystemStatus controls; psram_mode guarded by `totalPsramKb_ > 0` |
| Light mode | `#preview-section` background override added; day mode preview bar now white |

**Backlogged from this sprint (per user Q decisions):**
- Device-side WS progress events during OTA (Q1-B); XHR `upload.onprogress` used instead
- Nightly pre-release channel in version badge (Q2-B); only stable releases shown
- Live test: flash binary + verify version (requires hardware access with known binary on GitHub releases)

### Retrospective

**What went well:**
- `onPostBinary` cleanly separated from `onPost` (no RAM buffering for large binaries)
- Dual-OTA partitions already in place; no CSV changes needed
- Browser-direct GitHub API (CORS OK on public repos) avoids device internet access
- `checkForUpdate()` uses sessionStorage to rate-limit GitHub API calls (1 hr TTL)
- `OtaState.h` inline globals give clean shared state between the HTTP route and module without any RTOS sync overhead
- `flash_chip_mode` / `psram_mode` PAL functions fit the existing pattern cleanly; compile-time `CONFIG_SPIRAM_MODE_OCT` is the reliable OPI indicator

**What was tricky:**
- `ota_end` re-fetches the next OTA partition via `esp_ota_get_next_update_partition(nullptr)` since `set_boot_partition` is not called before `ota_end`; easy to miss
- Light mode required an explicit `#preview-section` background override because sticky positioning pins the dark base color through the body override

**Seeds for future sprints:**
- Sprint 2 (CI Release Pipeline) is the next step: assets must be published before the GitHub tab or version badge show anything useful
- Live OTA test (flash + verify version change) is backlogged until Sprint 2 ships firmware assets

---

## Sprint 2 — CI Release Pipeline {#sprint-2}

> **Scope:** Attach firmware binaries as GitHub release assets on every tagged release, and add a nightly pre-release that rebuilds automatically each night. These assets are what `FirmwareUpdateModule`'s GitHub tab fetches.

**Depends on:** Sprint 1 (asset naming convention must match what `FirmwareUpdateModule` expects).

**Complexity:** S (YAML only; no C++ or Python changes).

### Asset naming convention

| Asset | Source path | Matches env |
|-------|-------------|-------------|
| `projectMM-esp32dev.bin` | `.pio/build/esp32dev/firmware.bin` | `esp32dev` |
| `projectMM-esp32s3_n16r8.bin` | `.pio/build/esp32s3_n16r8/firmware.bin` | `esp32s3_n16r8` |
| `projectMM-pc-macos.tar.gz` | `deploy/build/pc/macos/projectMM` | `PC` (macOS CI runner) |
| `projectMM-pc-windows.zip` | `deploy/build/pc/windows/projectMM.exe` | `PC` (Windows, Sprint 3) |

### Scope (confirmed)

**`.github/workflows/release.yml` — aligned and complete:**

- Triggered by `push: tags: ['v*']` or `workflow_dispatch` with tag input.
- PC build: `astral-sh/setup-uv@v5` + `uv run deploy/build.py -target pc` (aligned with `ci.yml`).
- ESP32 builds: Python 3.12 pinned, PlatformIO pinned to `<7`, PlatformIO package cache added (both gaps vs `ci.yml` fixed).
- `upload-assets` job uses `gh release upload --clobber` after all three build jobs pass.

**`.github/workflows/nightly.yml` — new:**

- Triggered on `schedule: cron: '0 2 * * *'` (02:00 UTC daily) and `workflow_dispatch`.
- Identical build matrix to `release.yml` (macOS PC + esp32dev + esp32s3_n16r8).
- `publish-nightly` job: deletes existing `nightly` release + tag, re-creates as pre-release titled `Nightly (YYYY-MM-DD)` with short commit SHA in notes. Idempotent: the `gh release delete ... || true` guard handles first run.
- The nightly pre-release appears in `FirmwareUpdateModule`'s GitHub releases tab with a "pre-release" badge.

**Backlogged from this sprint:**

- `scripts/list_pio_envs.py` + `deploy/build.py --all-envs`: not needed while only 2 ESP32 envs exist; pick up when ESP32-P4 is added (Release 8 Sprint 1).
- PC Linux build artifact: macOS binary covers the main use case for now.

### Definition of Done

- [x] `release.yml`: PC build uses `uv run deploy/build.py -target pc` (was raw cmake)
- [x] `release.yml`: ESP32 jobs pin Python 3.12 and `platformio<7` (was `3.x` + unpinned)
- [x] `release.yml`: PlatformIO package cache added to both ESP32 jobs
- [x] `nightly.yml` created: cron 02:00 UTC + `workflow_dispatch`; builds macOS PC + esp32dev + esp32s3_n16r8
- [x] `nightly.yml`: `publish-nightly` job deletes and re-creates `nightly` pre-release (idempotent)
- [x] Asset names match `FirmwareUpdateModule` expectations (`projectMM-{env}.bin`)

### Result

| Metric | Value |
|--------|-------|
| `release.yml` | Aligned with `ci.yml`; tag-triggered; 3 build jobs + upload |
| `nightly.yml` | New; cron 02:00 UTC; delete+recreate `nightly` pre-release |
| Asset naming | `projectMM-esp32dev.bin`, `projectMM-esp32s3_n16r8.bin`, `projectMM-pc-macos.tar.gz` |
| Python/PlatformIO | Pinned to 3.12 and `<7` in both workflows (consistent with `ci.yml`) |
| Unit tests | 375/375 (no new tests; YAML-only sprint) |

### Retrospective

**What went well:**
- `release.yml` already existed with the core structure; this sprint was alignment + nightly, not a rebuild from scratch
- `gh release delete nightly --yes --cleanup-tag 2>/dev/null || true` pattern is clean and idempotent; no third-party action needed
- Build matrix in `nightly.yml` is identical to `release.yml` so both stay in sync by copy

**What was tricky:**
- `release.yml` had `python-version: '3.x'` and unpinned PlatformIO; these would have broken on PlatformIO 7 release or a Python 3.13 runner update (same issue `ci.yml` already fixed months ago)

**Seeds for future sprints:**
- Sprint 3 (Windows) adds `projectMM-pc-windows.exe` to both `release.yml` and `nightly.yml`
- Release 8 Sprint 1 (ESP32-P4) adds a third ESP32 build job; at that point `list_pio_envs.py` becomes worth adding to avoid three copies of the same job
- Once a tagged release exists, run a manual `workflow_dispatch` to verify the upload-assets path end-to-end

---

## Sprint 3 — Windows Build {#sprint-3}

> **Scope:** projectMM builds and runs as a native Windows binary (CMake + Clang/Ninja via llvm-mingw). CI job produces a `.zip` release artifact, and both `release.yml` and `nightly.yml` gain a `build-pc-windows` job. macOS build is unaffected.

**Deferred from:** Release 5 original scope.

### Planned scope

- `#ifdef _WIN32` guards in `WsServer.h` and `Pal.h` (Winsock2 instead of POSIX sockets).
- `ws2_32` link in `CMakeLists.txt` and `tests/CMakeLists.txt`.
- GitHub Actions CI job on `windows-latest` (build + unit tests); adds `projectMM-pc-windows.zip` to release and nightly artifact lists.
- `deploy/build.py`: `-G Ninja` on Windows (single-config generator, binary at predictable path).

**Additional work discovered during implementation:**

- `src/pal/MemoryStats.h`: Windows branch using `GetDiskFreeSpaceExA` (no `sys/statvfs.h`).
- `tests/ws_test_client.h`: full rewrite with `_wstc*` socket shims for Winsock2 compatibility.
- `tests/test_module_manager.cpp`, `tests/test_reorder.cpp`: fix hardcoded `/tmp/` paths to relative paths (no `/tmp/` on Windows).
- `deploy/unittest.py`: add `encoding='utf-8'` to markdown write (Windows default codec lacks emoji support); add blank-line stripping from `run-tests.log` output.
- `deploy/_lib.py`: add `pc_platform()` helper (`"windows"` / `"macos"` / `"linux"`).
- All deploy scripts (`build.py`, `run.py`, `livetest.py`, `summarise.py`, `unittest.py`): paths updated from `deploy/build/pc/` to `deploy/build/pc/{platform}/` and logs from `*-pc.log` to `*-pc-{platform}.log`.
- **Socket code sharing:** `src/pal/PcSocketShims.h` created as a shared header with unified `_ws*` shim functions (open, close, accept, connect, recv, send, wait). `src/pal/PcSockets.h` merged in and deleted. `WsServer.h` and `ws_test_client.h` both include `PcSocketShims.h`; `ws_test_client.h` no longer has its own `_wstc*` duplicates.
- **Windows MemBoot/MemLive:** `pal::free_heap_bytes()` on Windows implemented via `VirtualQueryEx` (walks committed private virtual memory regions; "free" = 512 MB ceiling minus committed). `pal::total_heap_kb()` returns the matching ceiling. `pal::s_freeHeapCache_()` caches the last scan so `max_alloc_bytes()` avoids a second scan in the same tick. `MemBoot` and `MemLive` lines now appear in the Windows server log with correct per-module deltas.
- **Output file improvements:** `live-results-pc.json` renamed to `live-results-pc-{platform}.json`; `live-results-all.json` dropped entirely. `docs/status/live-results.md` split into per-env files (`live-results-pc-windows.md`, `live-results-esp32dev.md`, `live-results-esp32s3_n16r8.md`). `livetest_out.txt` deleted. `deploy/summarise.py` rewritten to read per-device JSON files directly.
- **`docs/developer-guide/deploy.md`:** fully updated for Windows (toolchain requirements, Ninja, llvm-mingw, `uv run` throughout, per-platform binary paths, CI table with Windows row, log file table).

### Definition of Done

- [x] `src/core/WsServer.h`: Winsock2 shims replace POSIX socket calls under `#ifdef _WIN32`.
- [x] `src/pal/Pal.h`: UDP functions (`udp_bind`, `udp_recv`, `udp_send`, `udp_broadcast`) compile on Windows.
- [x] `src/pal/MemoryStats.h`: Windows branch provides `getMemoryStats()` via `GetDiskFreeSpaceExA`.
- [x] `CMakeLists.txt` + `tests/CMakeLists.txt`: `ws2_32` linked on Windows.
- [x] `tests/ws_test_client.h`: cross-platform socket shims; test helper compiles on Windows.
- [x] `deploy/build.py`: Ninja generator selected on Windows; binary at `deploy/build/pc/windows/projectMM.exe`.
- [x] All 375 unit tests pass on Windows (Clang 18 + llvm-mingw-ucrt + Ninja).
- [x] `ci.yml`: `build-pc-windows` job (build + unit tests).
- [x] `release.yml` + `nightly.yml`: `build-pc-windows` job; `.zip` artifact included.
- [x] Deploy scripts use `deploy/build/pc/{platform}/` paths; macOS logs remain `*-pc-macos.log`.
- [x] All 13 live test groups pass on Windows (`all_pc.py: 4 passed, 0 failed`).
- [x] `src/pal/PcSocketShims.h`: unified socket shim header; `PcSockets.h` merged in and deleted; `WsServer.h` and `ws_test_client.h` both include `PcSocketShims.h`.
- [x] `pal::free_heap_bytes()` on Windows via `VirtualQueryEx`; `MemBoot`/`MemLive` lines appear in Windows server log with correct per-module deltas.
- [x] Live result files split per platform (`live-results-pc-{platform}.json`); per-env `docs/status/live-results-*.md` files generated; `live-results-all.json` dropped.
- [x] `docs/developer-guide/deploy.md` updated: Windows toolchain requirements, `uv run` throughout, per-platform paths, CI table with Windows row.

### Result

| Metric | Value |
|--------|-------|
| Unit tests (Windows) | 375 / 375 passed |
| Test assertions (Windows) | 1807 / 1807 passed |
| Live test groups (Windows) | 13 / 13 passed (133 assertions) |
| `all_pc.py` result | 4 / 4 steps passed |
| Toolchain | Clang 18.1.8 + llvm-mingw-20240619-ucrt-x86_64 + Ninja |
| Build target | `projectMM.exe` (Windows x86-64) |
| Files changed | 50 source, deploy, docs, and CI files |
| macOS tests (unaffected) | unchanged (375 pass in CI) |
| Windows MemBoot | Correct per-module deltas via VirtualQueryEx (frag% display deferred — see backlog) |
| Socket shim files | `PcSocketShims.h` unified; `PcSockets.h` deleted |

### Retrospective

**What went well:**
- The socket shim pattern (`_ws*` unified in `PcSocketShims.h`) kept platform branches out of class bodies and eliminated the duplicate `_wstc*` block that had grown alongside the original `_ws*` set.
- `pc_platform()` in `_lib.py` gives a single source of truth for the three-way platform string; all deploy scripts and CI reference it.
- UDP broadcast loopback (Art-Net test5) works on Windows without any changes.
- `VirtualQueryEx` gives realistic, per-module heap deltas in `MemBoot` — the approach is correct even though the frag% display has a pending fix.
- Splitting `live-results-all.json` into per-platform files and `live-results.md` into per-env files removes the aggregation step and makes each device's results self-contained.

**What was tricky:**
- `sys/statvfs.h` (MemoryStats.h) and `arpa/inet.h` (ws_test_client.h) are not available on Windows and required additional platform guards not in the original scope.
- `/tmp/` hardcoded in several test files causes silent failures on Windows (file not written, module not loaded, `findById` returns nullptr). Fixed by switching to relative paths.
- `std::filesystem::path::write_text` on Windows uses the system default encoding (cp1252) which cannot encode emoji (`✅`) used in `test-results.md`. Fixed by passing `encoding='utf-8'`.
- The `build/pc/` flat layout conflated macOS and Windows artifacts. Restructured to `build/pc/{platform}/` in the same sprint.
- **Latent dangling-pointer bug exposed by Windows:** `DriverLayer` stores raw `EffectsLayer*` pointers in `sources_[]`. When `delete_all_modules()` freed an `EffectsLayer`, `driver1` retained a stale pointer and crashed on the next `loop()` tick. macOS tolerated the dangling access; Windows terminated the process. Fixed by adding `Module::onInputRemoved(Module*)`.
- **Windows heap measurement:** `HeapWalk` (Win32 default heap) and `GlobalMemoryStatusEx` (system-wide RAM) were tried and rejected before settling on `VirtualQueryEx`. HeapWalk walks the wrong heap (Win32 vs UCRT malloc), giving ~20 KB values that triggered `check_alloc()` denial and crashed the server. GlobalMemoryStatusEx returns 4 GB+ with no per-allocation granularity.
- **frag% overflow:** `largNow * 100u` overflows `uint32_t` at ~500 MB values. Fixed in `pal::memEvent()` with a `(uint64_t)` cast; the same overflow exists in `StatefulModule.h` and `Scheduler.cpp` and is deferred to the backlog (see index.md).

**Seeds for future sprints:**
- Linux PC build is CI-tested only on macOS. A `ubuntu-latest` CI leg would close the triangle (low effort: same `uv run deploy/build.py -target pc` command, `linux` slug already in `pc_platform()`).
- The timing-sensitive test `Scheduler timing accumulator tracks SpinModule within 5%` occasionally flakes under heavy CI load on Windows (passes in isolation). Consider widening epsilon or moving to a dedicated timing fixture.
- Windows MemBoot frag% accuracy: apply the `(uint64_t)` overflow fix to `StatefulModule.h` and `Scheduler.cpp`, and fix call order (max_alloc before free_heap in Scheduler). Tracked in the backlog.
- Effects animate slowly in the WebGL preview on Windows but not on macOS. Root cause not yet identified (push-rate throttle, time-unit mismatch, or browser queue lag). Tracked in the backlog.

---

## Sprint 5 — Scenario Baseline and `extends` {#sprint-5}

> **Scope:** Populate `deploy/test/scenario-baseline.json` from a real ESP32 run; add `"extends"` inheritance to scenario files; wire `--compare-baseline` into `deploy/all.py`.

**Deferred from:** Sprint 10 retrospective seeds.

### Planned scope

- Run `deploy/scenario.py --update-baseline` against MM-70BC (ESP32-S3); commit result.
- Implement `"extends"` key (single-level): load parent steps and prepend them; child metadata wins.
- `deploy/all_pc.py`: after live tests, start the PC server and run `deploy/scenario.py --compare-baseline`; print warning on regressions (non-fatal).
- Add `base-pipeline-64x64.json` and `four-layers.json` stress scenarios, both using `"extends"`.

**Complexity:** M

### Definition of Done

- [x] `deploy/scenario.py` `load_scenario()`: single-level `"extends"` resolves parent file and prepends parent steps
- [x] `deploy/live_suite.py` `run_scenario()`: same `extends` resolution for live tests
- [x] `tests/test_scenarios.cpp` `resolve_extends()`: same resolution so C++ scenario replay handles the new files
- [x] `deploy/test/scenarios/base-pipeline-64x64.json`: extends `base-pipeline-32x32`, adds resize to 64x64
- [x] `deploy/test/scenarios/four-layers.json`: extends `two-layers`, adds GameOfLife + Noise layers
- [x] `deploy/all_pc.py`: `_run_scenario_baseline()` starts PC server, runs scenario `--compare-baseline`, non-fatal
- [x] `deploy/test/scenario-baseline.json`: populated from MM-70BC (ESP32-S3); 7 scenarios, all steps measured
- [x] 375/375 unit tests pass; all scenario replay tests include extended scenarios

### Result

| Metric | Value |
|--------|-------|
| Unit tests | 375/375 pass (20 new assertions from extended scenario replay) |
| PC live tests | 13/13 PASS (including 2 new extended scenarios) |
| Baseline | Populated from MM-70BC: 7 scenarios, ~177 KB free heap at base pipeline |
| Scenarios | 7 files (5 pre-existing + `base-pipeline-64x64`, `four-layers`) |

**Backlogged from this sprint:**
- `system_fps` baseline threshold too tight (50%+ swings between runs on hardware); tracked in cross-release backlog.
- Recursive `extends` (parent can itself extend) deferred until a chain is actually needed.

### Retrospective

**What went well:**
- Single-level `extends` is a clean pattern: parent steps first, child steps appended, child metadata wins. No ambiguity.
- The three places that load scenario JSON (`scenario.py`, `live_suite.py`, `test_scenarios.cpp`) each got identical logic in ~8 lines; no shared abstraction needed at this scale.
- `_run_scenario_baseline()` in `all_pc.py` cleanly manages its own server lifetime (start, run, terminate) as a self-contained helper.

**What was tricky:**
- `system_fps` is too volatile for a 20% threshold on hardware (WiFi task preemption causes 30-65% swings between identical runs). The baseline pass/fail signal is unreliable for fps; heap metrics are stable and useful.
- The live suite (`live_suite.py`) loads scenario JSON independently of `scenario.py`, so `extends` resolution had to be added in three places. A shared Python utility would reduce duplication if more scenario features are added.

**Seeds for future sprints:**
- Scope baseline checks to heap metrics only (`heap_free`, `max_alloc`); skip `fps` or widen its threshold to 50%.
- Recursive `extends` if scenario hierarchies deepen.

---

## Sprint 6 — Static RAM Hardening for Classic ESP32 {#sprint-6}

> **Scope:** Reduce the permanent `.bss` footprint on esp32dev (no PSRAM) to give module setup more headroom. The log ring buffer and WiFi buffer allocation are the two largest tunable levers.

**Identified in:** R6S8 live device analysis (esp32dev free-heap floor ~109 KB, only 19 KB above 90 KB reserve; fragmentation 55%+).

### Planned scope

- Set ring to 32 entries x 64 bytes = 2 KB on all devices. Saves 6 KB vs the original 8 KB ring on classic ESP32. Trade-off: the ring holds ~32 lines instead of ~64.
- Tune WiFi dynamic RX buffer count: `-DCONFIG_ESP32_WIFI_DYNAMIC_RX_BUFFER_NUM=16` was attempted in `build_flags` but the symbol is already defined in the framework's pre-compiled `sdkconfig.h`, causing a redefinition warning. Flag removed; WiFi buffer count cannot be overridden this way with the Arduino framework blob.
- Upgrade `pal::check_alloc` to a dual guard: `free_heap_bytes() >= bytes + reserve` AND `max_alloc_bytes() >= bytes`. Surface the failure reason via `printf` (`"check_alloc: reserve violation"` vs `"check_alloc: largest block too small"`).

**Complexity:** S

### Definition of Done

- [x] `src/core/Logger.cpp`: `LOG_RING_CAP = 32`, `LOG_RING_ENTRY = 64` (2 KB total)
- [x] `platformio.ini`: `-DCONFIG_ESP32_WIFI_DYNAMIC_RX_BUFFER_NUM=16` attempted and removed — conflicts with pre-compiled `sdkconfig.h` in Arduino framework blob
- [x] `src/pal/Pal.h` `check_alloc()`: dual guard checks both free heap reserve AND max contiguous block; `printf` on failure
- [x] `tests/test_logger.cpp`: ring overflow test updated for 32-entry cap (38 entries pushed, 32 survive from `entry6`)
- [x] esp32dev and esp32s3_n16r8 build successfully
- [x] 375/375 unit tests pass

### Result

| Metric | Value |
|--------|-------|
| Ring size | 32 x 64 = 2 KB (was 64 x 128 = 8 KB, saves 6 KB .bss) |
| WiFi RX buffers | Not changed — symbol already defined in framework `sdkconfig.h`; `-D` override causes redefinition warning and was removed |
| `check_alloc` | Dual guard: free-heap reserve + max-alloc block; printf on refusal |
| Unit tests | 375/375 pass |
| esp32dev build | SUCCESS |
| esp32s3_n16r8 build | SUCCESS |

**Backlogged from this sprint:**
- Verify WiFi buffer flag runtime effect on hardware (depends on pioarduino compiling WiFi component from source vs precompiled blob).
- Update MemBoot/MemLive baseline table in docs with post-hardening numbers from MM-C1BC (requires live flash and measurement).

### Retrospective

**What went well:**
- Ring size change is a 2-line edit in `Logger.cpp` with a single test update; zero risk.
- Dual `check_alloc` guard closes the fragmentation blind spot cleanly — the previous check passed when total free was enough but no single block was large enough to satisfy the allocation.
- `printf` for the guard failure message avoids a Logger dependency in `Pal.h`.

**What was tricky:**
- `-DCONFIG_ESP32_WIFI_DYNAMIC_RX_BUFFER_NUM=16` in `build_flags` causes a redefinition warning: `sdkconfig.h` in the pre-compiled Arduino framework blob already defines the symbol. The WiFi component is not compiled from source, so Kconfig values are fixed at framework build time and cannot be overridden via compiler flags. Removed the flag; WiFi buffer tuning requires a custom framework build or a `sdkconfig.defaults` approach outside the standard pioarduino setup.

**Seeds for future sprints:**
- WiFi RX buffer tuning via `sdkconfig.defaults` (requires custom framework build); backlogged.
- Move ring buffer to PSRAM-backed heap allocation in `setup()` if 2 KB .bss still matters (requires PAL extension).

---

## Sprint 7 — `GET /api/log` Frontend Panel {#sprint-7}

> **Scope:** Surface the existing ring buffer (R6S2) in the frontend as a live log panel, removing the need for a serial monitor during field debugging.

**Identified in:** R6S2 retrospective ("ring buffer exists; streaming it to the frontend is the obvious next step") and R6 backlog.

### Planned scope

- WS push is already in place per-line via `g_logWsPushFn` (format `{"t":"log","m":"..."}`). Sprint scope is completing the frontend panel.
- Frontend enhancements: WARN/ERROR line colouring (keyword match); auto-scroll pauses on manual scroll-up; backfill history from `GET /api/log` on WS connect.
- `LOG_MAX_LINES = 100` JS constant; clear button resets scroll state.

**Complexity:** S

### Definition of Done

- [x] `src/frontend/app.js`: `_logClass(text)` colours lines containing `warn` (amber) or `error`/`fail` (red)
- [x] `src/frontend/app.js`: `logAtBottom` flag; auto-scroll only when panel is scrolled to bottom; pauses on manual scroll-up
- [x] `src/frontend/app.js`: `GET /api/log` fetched on `wsConn.onopen`; ring entries backfilled into panel
- [x] `src/frontend/app.js`: clear button resets `logAtBottom = true`
- [x] `src/frontend/style.css`: `.log-warn` (amber) and `.log-error` (red) classes; light-mode overrides
- [x] PC live tests pass (no regressions)

### Result

| Metric | Value |
|--------|-------|
| Log panel | Collapsible below module list; `LOG_MAX_LINES = 100` |
| WS push | Per-line `{"t":"log","m":"..."}` format (pre-existing); kept as-is |
| Coloring | `warn` lines amber; `error`/`fail` lines red; light-mode overrides |
| Auto-scroll | Pauses on manual scroll-up; resumes when scrolled back to bottom |
| History backfill | `GET /api/log` fetched on WS connect; all ring entries added to panel |
| PC live tests | 13/13 PASS |

**Backlogged from this sprint:**
- Timestamp and log level as separate columns (structured rows) deferred; raw message text is sufficient for current debugging needs.
- Batched WS push (`{"type":"log","entries":[...]}`) deferred; per-line push at current log rates does not cause measurable overhead.

### Retrospective

**What went well:**
- The per-line WS push (`g_logWsPushFn`) and frontend handler were already in place. Sprint 7 completed the UX: colouring, scroll-pause, and history backfill.
- History backfill on WS connect (4 lines) means a browser that opens 10 s after boot sees the startup log immediately — the most common debugging scenario.
- Keyword-based colouring (no prefix parsing) works with the actual log message format, which does not use systematic level prefixes.

**What was tricky:**
- Scroll-pause needs a `passive: true` scroll listener and an explicit `logAtBottom` flag tracking `scrollTop + clientHeight >= scrollHeight - 5`. The 5 px tolerance avoids false "not at bottom" on fractional scroll positions.

**Seeds for future sprints:**
- If log volume grows, consider adding a `"level": "warn"|"error"` field to the WS frame so colouring is exact rather than keyword-matched.

---

## Sprint 8 — Heap Safety, HTTP OOM Hardening, Live-Test Correctness, and `isPermanent()` Removal {#sprint-8}

> **Scope:** Four interrelated changes that close the remaining stability gaps on classic ESP32 and clean up dead runtime scaffolding: a per-module opt-in heap check before committing control changes, OOM recovery in the HTTP layer, a set of live-test correctness fixes that had been producing spurious duplicate modules, and full removal of the `isPermanent()` mechanism that turned out to be dead code.

**Identified in:** MM-C1BC crash (70x28 GridLayout saved to LittleFS; on browser refresh `serializeJson` to `std::string` threw `std::bad_alloc` → abort); live-test review (PreviewModule top-level, duplicate SystemStatusModule/FirmwareUpdateModule from scenario scripts, Windows MD file written on macOS).

---

### Part A: Per-module `controlAllocBytes` heap guard

**Problem:** A user could resize GridLayout to 70x28 (1960 pixels). On a fresh boot the allocation succeeded. After WiFi and the HTTP server started, free heap was ~60 KB with a largest block of ~36 KB. On browser refresh `GET /api/modules` called `serializeJson(doc, std::string body)` — the growing-string `operator new` chain threw `std::bad_alloc` and the device aborted.

**Root cause in two parts:**
1. `setControl("width", 70)` had no heap check; the value was saved to LittleFS and survived reboots.
2. `serializeJson` used a growing `std::string` that fragmented the already-tight heap.

**Fix in `StatefulModule.h`:**

- `readThrough(ControlDescriptor&)`: static helper that reads a control's current value as `float` (mirrors the existing `writeThrough`).
- `virtual size_t controlAllocBytes(const char* key) const`: returns 0 by default (opt-in; modules with no significant heap impact need not override it).
- Both `setControl()` overloads: save old value with `readThrough`, write new value, call `controlAllocBytes(key)`, call `pal::check_alloc(need)` if `need > 0`, revert with `writeThrough(old)` and return `false` if the check fails. No `onUpdate()` is called on failure; the control stays at its previous value.

**Fix in `GridLayout.h`:**

- `safeWidth_`, `safeHeight_`, `safeDepth_` (uint32_t, default 10/10/1): the last dimensions successfully committed to DriverLayer.
- `controlAllocBytes()` override: computes `(newNPix - safeNPix) * sizeof(RGB) * 2` (EffectsLayer double-buffer delta); returns 0 for shrinks.
- `onUpdate()`: updates safe fields and rebuilds only after the heap check passes (the framework reverts the control automatically on failure).
- `buildMappings_()`: changed to `new (std::nothrow)` with a null-check log and early return on OOM.
- `setup()`/`teardown()`: initialize/reset safe fields.

```cpp
size_t controlAllocBytes(const char* /*key*/) const override {
    const uint32_t newNPix = (uint32_t)width_ * height_ * depth_;
    const uint32_t safeNPix = (uint32_t)safeWidth_ * safeHeight_ * safeDepth_;
    return newNPix > safeNPix ? (newNPix - safeNPix) * sizeof(RGB) * 2 : 0;
}
```

**New tests (`tests/test_layouts.cpp`, +3):**
- `GridLayout - growing dimensions updates mappingCount` (width 10→16, height 10→16)
- `GridLayout - shrinking dimensions updates mappingCount` (32x32 → 8x8)
- `GridLayout - healthReport reflects current dimensions after resize`

---

### Part B: HTTP OOM hardening

**Problem:** `serializeJson(doc, std::string body)` uses `std::string::push_back` internally. On a heap-fragmented ESP32 this triggers a growing series of reallocations (16 → 32 → 64 → … → N bytes), each of which can throw `std::bad_alloc`. The final `HttpResponse{body}` string construction was also a heap allocation.

**Fix in `AppRoutes.cpp`:** All GET routes that serialized a `JsonDocument` to a `std::string` now use:

```cpp
std::string body;
body.reserve(measureJson(doc) + 1);   // one allocation, exact size, no growth
serializeJson(doc, body);
return HttpResponse{200, "application/json", std::move(body)};
```

`measureJson(doc)` traverses the document without allocating, returns the exact byte count. `reserve()` does a single heap allocation of that size. `serializeJson` then fills the string without reallocating. `std::move` steals the buffer into `HttpResponse` without copying. Net result: one heap allocation per response instead of O(log N).

**Fix in `HttpServer.h` (ESP32 section):** All handler dispatch points — `onGet`, `onPost` (request-complete callback), `onDelete`, `onPatch` (request-complete callback) — now wrap the handler call in:

```cpp
try {
    auto resp = handler(...);
    req->send(resp.status, resp.contentType.c_str(), resp.body.c_str());
} catch (const std::bad_alloc&) {
    req->send(503, "application/json", R"({"error":"low heap"})");
}
```

The 503 response uses a string literal (no heap). This catches any remaining allocation failure (e.g. `JsonDocument` internal pool) and returns a clean HTTP error instead of calling `abort()`.

---

### Part C: Live-test correctness

**Problem 1: PreviewModule created as a top-level module.** `test0_infra` added `preview1` with no `parent_id`. `PreviewModule` belongs as a child of `DriverLayer` (per spec). Because `PreviewModule` was in `INFRA_TYPES`, it survived `delete_all_modules()` and accumulated as an orphan across tests. Scenario scripts tried to add `preview1` with `parent_id="driver1"` but `add_or_exists` silently accepted the already-running top-level instance.

**Problem 2: Duplicate singleton modules.** Scenario files include steps for `NetworkModule`, `SystemStatusModule` etc. When the running instance had a different id than the scenario's id (e.g. device has `systemstatus1`, scenario adds `sysinfo1`), `add_or_exists` would create a second instance. Same for `FirmwareUpdateModule`: `ensureInfraModules()` recreates it on every boot, so it always survives `delete_all_modules()`, yet the scenario runner could add a second one under a new id.

**Problem 3: `live-results-pc-windows.md` written on macOS.** `deploy/live/live-results-pc-windows.json` is committed from Windows CI. On macOS, `summarise.py` read it and wrote `docs/status/live-results-pc-windows.md`. The per-env MD should only be written by the machine that actually ran those tests.

**Fixes in `deploy/live_suite.py`:**

- `PreviewModule` removed from `INFRA_TYPES`: it is not infrastructure — it requires a parent driver and must be re-created per-test.
- New `SINGLETON_TYPES = INFRA_TYPES | {"FirmwareUpdateModule"}`: types where only one instance should ever exist.
- `_scenario_step`: before `add_or_exists`, checks `type_ in SINGLETON_TYPES and type_ in client.types_present()`. If true, logs a skip and returns success — prevents a second instance being created when the live state has one under a different id.
- `test0_infra`: removed the top-level `preview1` add (no driver exists at that point).
- `test1_ripples_pipeline`: adds `preview1` as child of `driver1` right after `driver1` is created.
- `test5_artnet_loopback`: adds `preview_tx` as child of `tx_drv` and `preview_rx` as child of `rx_drv`.
- `test7_multi_layout`: adds `preview7` as child of `driver7`.

**Fix in `deploy/summarise.py`:**

- `CURRENT_PC_PLATFORM` derived from `platform.system()` at module load (`"darwin"` → `"macos"`, etc.).
- `_write_live_results_md`: skips writing `live-results-pc-{other}.md` when `env != f"pc-{CURRENT_PC_PLATFORM}"`. The foreign-platform JSON data is still loaded for the `index.md` summary table; only the per-env MD file is gated.

---

### Part D: FirmwareUpdateModule user documentation

Added `docs/modules/system/firmware-update-module.md` covering: what the module does (surfaces OTA progress; upload handled by `AppRoutes`), the two controls (`update_status`, `update_pct`), three ways to flash (browser file picker, URL API call, `uv run deploy/flash.py`), and platform notes (URL OTA returns 501 on PC). Added to `mkdocs.yml` nav and to the category table and reference list in `docs/user-guide/modules/index.md`.

---

### Part E: Remove `isPermanent()`

**Problem:** `isPermanent()` was a virtual method on `StatefulModuleBase` intended to prevent certain modules from being deleted at runtime. `ModuleManager` was the only class that returned `true`. However, `ModuleManager` is never placed in `owned_[]` — it manages the list but is not part of it. This meant the `isPermanent()` check in `removeModule()` was never triggered. The mechanism was dead code, and its presence was actively misleading: it suggested `FirmwareUpdateModule` should be permanent (it had the override until Sprint 8 Part D), when the correct safety net is the boot guard in `ensureInfraModules()`.

**Root cause:** `ModuleManager` can be targeted via its `kId` for control updates (via the special-case path in `setControl`), but it is never added to `owned_[]` via `addModule`. `removeModule()` iterates `owned_[]`, so it can never find and delete `ModuleManager`. The 403 Permanent response in `AppRoutes.cpp` was therefore unreachable.

**Fix:**

- `src/core/StatefulModule.h`: removed `virtual bool isPermanent() const` declaration.
- `src/core/ModuleManager.h`: removed `bool isPermanent() const override { return true; }`; removed `RemoveResult::Permanent` from the enum; updated `removeModule()` comment.
- `src/core/ModuleManager.cpp`: removed `isPermanent()` check in `removeModule()`; removed `isPermanent()` check in `replaceModule()`; removed `obj["permanent"]` from `getModulesJson()`.
- `src/core/AppRoutes.cpp`: removed `case RemoveResult::Permanent` (403) from the DELETE handler; updated replace error message to remove mention of "permanent".
- `src/frontend/app.js`: replace button and delete button now always rendered — `mod.permanent` was `undefined` for all modules anyway (field no longer emitted by the server).
- `tests/test_module_manager.cpp`: removed `ModuleManager - isPermanent returns true` test.
- `tests/test_system_info.cpp`: removed `FirmwareUpdateModule is permanent` test.

---

### Definition of Done

- [x] `src/core/StatefulModule.h`: `readThrough()`, `controlAllocBytes()` virtual hook, heap check in both `setControl()` overloads with auto-revert on failure
- [x] `src/modules/layouts/GridLayout.h`: `safeWidth_/Height_/Depth_` safe dimension tracking; `controlAllocBytes()` override; `buildMappings_()` uses `new (std::nothrow)`
- [x] `tests/test_layouts.cpp`: 3 new GridLayout resize tests; 378/378 pass
- [x] `src/core/AppRoutes.cpp`: all GET JSON routes use `measureJson` + `reserve` + `std::move`; no growing-string allocation
- [x] `src/core/HttpServer.h` (ESP32): `try/catch(std::bad_alloc)` in all four handler dispatch points; returns HTTP 503 on OOM
- [x] `deploy/live_suite.py`: `PreviewModule` removed from `INFRA_TYPES`; `SINGLETON_TYPES` guard in `_scenario_step` (includes `FirmwareUpdateModule`); `preview1/7/tx/rx` wired as children of their driver
- [x] `deploy/summarise.py`: `CURRENT_PC_PLATFORM` guard; `live-results-pc-windows.md` not written on macOS
- [x] `docs/modules/system/firmware-update-module.md` created; added to `mkdocs.yml` nav and module index
- [x] MM-C1BC: 70x28 GridLayout removed via `DELETE /api/modules/tree1`; device stable
- [x] `isPermanent()` virtual method removed from `StatefulModuleBase`; `RemoveResult::Permanent` enum value removed; all call sites in `ModuleManager.cpp`, `AppRoutes.cpp`, and `app.js` cleaned up; two now-stale tests removed
- [x] 376/376 unit tests pass; `mkdocs serve` produces no warnings for the new doc page

### Result

| Metric | Value |
|--------|-------|
| Unit tests | 376/376 pass (3 new GridLayout resize tests added, 2 stale `isPermanent` tests removed) |
| New virtual hook | `controlAllocBytes()` in `StatefulModuleBase`; default returns 0 (opt-in) |
| GridLayout | Rejects oversized resize when heap check fails; always allows shrink |
| HTTP OOM | `try/catch(std::bad_alloc)` in all ESP32 handler dispatchers; returns 503 |
| Serialization | `measureJson` + `reserve` = 1 allocation per response (was O(log N) growing chain) |
| Live test fix | PreviewModule always child of its DriverLayer; no more top-level orphans |
| Singleton guard | `SINGLETON_TYPES` prevents second instance of NetworkModule, SystemStatusModule, FirmwareUpdateModule etc. |
| summarise.py | `live-results-pc-windows.md` not written on macOS |
| FirmwareUpdateModule docs | New user-facing doc page; wired into mkdocs nav |
| `isPermanent()` | Removed entirely: virtual method, enum value, all call sites, frontend gate, 2 tests |
| Device recovery | MM-C1BC: bad 70x28 GridLayout deleted via REST; device stable |

### Retrospective

**What went well:**
- `controlAllocBytes` as a virtual hook with a zero default keeps the mechanism entirely opt-in: modules with no significant heap impact add no code and pay no overhead.
- `measureJson` + `reserve` eliminates the growing-string problem with no memory overhead and no static buffer: the heap allocation is still there, but it is now exactly one call of exactly the right size.
- `try/catch(std::bad_alloc)` in `HttpServer.h` is the correct safety net: even if `measureJson`+`reserve` is not used on some future route, the device will return 503 rather than crash.
- `SINGLETON_TYPES` in the scenario runner is a clean, low-ceremony fix: one set, one guard, solves both the SystemStatusModule and FirmwareUpdateModule duplication problems without touching the scenario JSON files.
- Removing PreviewModule from `INFRA_TYPES` and wiring it as a child of its driver per-test is architecturally correct and required no changes to the scenario JSON files (they already had `parent_id: "driver1"`).

**What was tricky:**
- Initial fix for AppRoutes used a `static char kJsonSerBuf[12288]` BSS buffer. Rejected: it added 12 KB of static RAM with no saving elsewhere. Replaced by the `measureJson`+`reserve` pattern which has the same single-allocation property with zero BSS cost.
- The `CURRENT_PC_PLATFORM` guard in `summarise.py` is for the per-env MD file only; the JSON data from other platforms is still loaded and appears in `index.md`. Care was needed not to break the cross-platform summary table.

**What was tricky (Part E):**
- `isPermanent()` looked load-bearing because it appeared in `removeModule()`, `replaceModule()`, the JSON output, and the frontend. Tracing the actual call graph revealed it was never reached: `ModuleManager` is not in `owned_[]`, so the check at `owned_[i].module->isPermanent()` was never `true` for any module.
- The boot guard in `ensureInfraModules()` / `ensureNetworkModules()` is the correct protection for infra modules: it recreates missing modules on the next reboot rather than refusing DELETE at the API level. This is more resilient and less surprising to users.

**Seeds for future sprints:**
- Other modules that allocate in `onUpdate()` (e.g. EffectsLayer on buffer resize) should also implement `controlAllocBytes()`.
- The `try/catch` in `HttpServer.h` only catches `std::bad_alloc`. A broader `catch (const std::exception&)` would catch any handler exception, which could be useful as the handler set grows.
- The `SINGLETON_TYPES` guard prevents a second instance but does not fix the id mismatch (the running module may have a different id than the scenario expects). A future improvement would be a `get_or_create_by_type` helper that returns the existing instance id if one is found.

---

## Sprint 9 — `select` Control Type {#sprint-9}

> **Scope:** Add `CtrlType::Select` to the control system: a `uint8_t`-backed dropdown registered via `addControl(..., "select")` followed by `addControlValue("label")` calls, or via a single `addControl()` call that takes a pre-declared static options array. Option strings are C string literals and live in flash (`.rodata`), not DRAM; only the pointer array costs heap, and with the static-array form even that is zero. The backing field stores a `uint8_t` index (1 byte), not the selected string. The schema emits an `"options"` array; the frontend renders a native `<select>` element. No changes to existing control types.

---

### Design decision: store index (`uint8_t`) or selected string?

This is the first design choice that must be made before any code is written.

#### Option A: store as `uint8_t` index (recommended)

The backing field holds the zero-based index of the selected option. Saved state JSON looks like `"waveform": 2`.

**Pros:**
- 1 byte in RAM and in saved JSON — critical on heap-constrained ESP32.
- Consistent with existing `Uint8` control type; `setControl()`, `saveState()`, `getControlValues()` all reuse the same numeric path with minimal changes.
- Fast in `loop()`: module code reads a `uint8_t` directly and uses it in a `switch` or array index — no string comparison.
- `controlAllocBytes()` returns 0 naturally (index is always 1 byte regardless of option count).

**Cons:**
- Saved state is not self-documenting: `"waveform": 2` requires knowing the options list to interpret.
- If option order changes between firmware builds, a saved index silently maps to the wrong option (breaking change). Option order must be treated as part of the API, the same as JSON key names.
- REST and WebSocket clients must look up the schema to translate an index to a label.

#### Option B: store as `char[]` string value

The backing field holds the selected label as a C string. Saved state JSON looks like `"waveform": "triangle"`.

**Pros:**
- Self-documenting in saved state and in logs.
- Robust to option reordering: the saved string still matches the right option after a firmware update that reorders the list (though renaming an option still breaks it).
- REST clients can post `{"waveform": "triangle"}` without knowing indices.

**Cons:**
- `char[N]` backing field: typically 16-32 bytes vs 1 byte for a `uint8_t`. On a module with four select controls that adds 60-124 bytes of RAM overhead.
- `loop()` must do `strcmp` or a linear search to map the string back to an integer branch — meaningfully slower on the hot path for effects modules.
- `setControl()` needs a new string-matching path: iterate options list to find the index, then write the string into the backing buffer. More code; more failure modes.
- Can still silently break if an option is renamed (different failure mode from index reordering, but equally possible).

#### Verdict: Option A (`uint8_t` index)

RAM and hot-path performance win on ESP32. The option-stability risk is the same class of breaking change as renaming a JSON key — already documented as requiring a version bump. The schema always includes the `"options"` array, so clients are never left guessing.

---

### Part A: memory strategy for option strings

This is the second design decision, and the most important for ESP32.

#### Where do the strings live?

`"sine"`, `"triangle"`, `"square"` are C string literals. On ESP32 (and on all targets) they are stored in `.rodata` — flash memory, not DRAM. Accessing them requires a flash read (cached), but they cost **zero bytes of DRAM**. This is true whether they appear as `addControlValue("sine")` inline arguments or as elements of a `static constexpr const char*[]` array.

The only DRAM cost is the **pointer array** that `ControlDescriptor::options` points to: 4 bytes per option on ESP32 (32-bit pointer). For a 4-option select that is 16 bytes of DRAM.

#### Two registration styles and their costs

**Style 1: `addControlValue()` — ergonomic, one small heap allocation**

```cpp
// in setup():
addControl(waveform_, "waveform", "select");
addControlValue("sine");
addControlValue("triangle");
addControlValue("square");
addControlValue("sawtooth");
```

The pointer array is heap-allocated during `setup()`. To avoid `realloc` churn, the first `addControl("select")` call pre-allocates a fixed-size slot array (e.g. 8 pointers = 32 bytes). Each `addControlValue()` fills the next slot; no reallocation until the pre-allocated capacity is exceeded. `clearControls()` frees the array on `teardown()`.

DRAM cost: 32 bytes pre-allocated pointer slots (fixed per select control, regardless of actual option count up to 8).

**Style 2: static array — zero heap, all in flash**

```cpp
// file scope or class body (own code):
static constexpr const char* kWaveforms[] = {"sine", "triangle", "square", "sawtooth"};

// in setup():
addControl(waveform_, "waveform", "select", kWaveforms, 4);
```

`kWaveforms` is a `constexpr` pointer array — it lives in `.rodata` (flash) alongside the string literals. The descriptor stores the pointer to `kWaveforms` directly. No heap allocation at any point. `clearControls()` does not free it.

Library-defined arrays work identically, provided they are declared `inline` in the header:

```cpp
// in the library header (C++17 inline variable — one definition across all TUs):
inline const char* const EMITTER_NAMES[EMITTER_COUNT] = {
    "orbitaldots", "swarmingdots", "audiodots", "lissajous",
    "borderrect",  "noisekaleido", "cube",       "fluidjet"
};

// in setup():
addControl(emitter_, "emitter", "select", EMITTER_NAMES, EMITTER_COUNT);
```

The `inline` keyword (C++17) guarantees the linker keeps exactly one copy of the pointer array in the final binary even when the header is included from multiple translation units. Without `inline` the linker might emit a copy per `.o` file, wasting flash. Either way no DRAM is used — `inline` just prevents flash duplication.

DRAM cost: 0 bytes. The array and all string data are in flash.

#### Distinguishing owned vs. borrowed options

`clearControls()` must know whether to `free(d.options)`. Add a single bit to `ControlDescriptor`:

```cpp
bool ownsOptions;  // true: heap-allocated by addControlValue(); false: static array
```

Set to `true` by `addControlValue()`, `false` by the static-array `addControl()` overload.

#### Recommended strategy

Use the static array form (`Style 2`) for any module that ships with a fixed option list — which is the common case (effects, drivers, layouts all have known-at-compile-time options). The `addControlValue()` form is available as convenience for prototyping or for option lists that are built dynamically from discovered resources (e.g. a list of available effects).

#### ControlDescriptor changes

```cpp
struct ControlDescriptor {
  const char* key;
  const char* uiType;
  CtrlType type;
  uintptr_t ptr;
  float minVal;
  float maxVal;
  float defVal;
  const char** options;   // pointer to option labels; null for non-Select
  uint8_t optionCount;    // number of valid entries in options
  bool ownsOptions;       // true: heap-allocated; free on clearControls()
};
```

Per-descriptor overhead for non-Select controls: 4 + 1 + 1 = 6 bytes (pointer + count + owns flag, with padding likely making it 8 bytes). For a module with 8 controls of which 1 is a 4-option static-array Select: 8 × 8 = 64 bytes extra DRAM — modest.

#### Complete memory picture (ESP32dev, 4-option static-array select)

| Item | Location | DRAM cost |
|------|----------|-----------|
| Option strings ("sine" etc.) | flash (.rodata) | 0 bytes |
| `kWaveforms[]` pointer array | flash (.rodata) | 0 bytes |
| `ControlDescriptor::options` pointer | heap (controls_ array) | 4 bytes |
| `ControlDescriptor::optionCount` | heap (controls_ array) | 1 byte |
| `ControlDescriptor::ownsOptions` | heap (controls_ array) | 1 byte |
| Backing `uint8_t waveform_` field | module instance (heap) | 1 byte |
| **Total extra DRAM per select** | | **~7 bytes** |

With `addControlValue()` style instead: add 32 bytes for the pre-allocated pointer slots on heap.

---

### Part B: `addControl` overloads and `addControlValue`

**Add `CtrlType::Select` to the enum in `StatefulModule.h`:**

```cpp
enum class CtrlType : uint8_t { Float, Uint8, Uint32, Bool, String, EditStr, FloatConst, Select };
```

**Static-array overload (preferred — zero heap):**

```cpp
// Register a select control backed by a uint8_t index. options must outlive the module
// (use static constexpr). min/max are derived from optionCount.
void addControl(uint8_t& variable, const char* key,
                const char* const* options, uint8_t optionCount);
```

Sets `CtrlType::Select`, stores the pointer directly, `ownsOptions = false`, `maxVal = optionCount - 1`.

**Dynamic `addControlValue()` overload (ergonomic, small heap allocation):**

```cpp
// Register a select control; call addControlValue() immediately after for each label.
// uiType must be "select" — required for API consistency with all other addControl overloads.
void addControl(uint8_t& variable, const char* key, const char* uiType);

// Append a label to the most recently registered Select control.
// Pre-allocates 8 pointer slots on first call; no realloc within that capacity.
void addControlValue(const char* label);
```

`addControlValue()` finds the last `CtrlType::Select` descriptor, allocates 8-slot pointer array on the first call (`ownsOptions = true`), fills the next slot, increments `optionCount`, updates `maxVal`.

**`clearControls()`:** iterate descriptors; for any with `ownsOptions == true`, call `free(d.options)`.

`maxVal` on the descriptor equals `optionCount - 1` in both cases, so the existing range-clamp in `setControl()` rejects out-of-range indices without changes.

---

### Part C: schema emission, value reads, and persistence

**`getSchema()` — add `Select` case:**

```cpp
case CtrlType::Select:
  c["value"] = *reinterpret_cast<const uint8_t*>(d.ptr);
  c["default"] = (uint8_t)d.defVal;
  {
    JsonArray opts = c["options"].to<JsonArray>();
    for (uint8_t j = 0; j < d.optionCount; ++j) opts.add(d.options[j]);
  }
  break;
```

The `"type"` field in the schema JSON is already `d.uiType` (`"select"`), so no other changes are needed for the frontend to identify the control.

**`getControlValues()` — add `Select` case:** identical to `Uint8` (emit the index as an integer).

**`setControl()` — add `Select` case:** identical to `Uint8` (clamp to `[0, optionCount-1]`, write through the `uint8_t*` pointer, call `onUpdate()`).

**`saveState()` / `loadState()`:** no changes needed — `Select` follows the `Uint8` save/load path (save as integer, load as integer via `applyPending_()`).

---

### Part D: frontend dropdown rendering (`app.js`)

`getSchema()` already emits `"type": "select"` for the control. The frontend `renderControl()` function currently renders sliders for numeric types and checkboxes for bools. Add a branch for `"select"`:

```js
if (ctrl.type === 'select' && Array.isArray(ctrl.options)) {
    const sel = document.createElement('select');
    ctrl.options.forEach((label, i) => {
        const opt = document.createElement('option');
        opt.value = i;
        opt.textContent = label;
        if (i === ctrl.value) opt.selected = true;
        sel.appendChild(opt);
    });
    sel.onchange = () => sendControlUpdate(modId, ctrl.key, parseInt(sel.value));
    return sel;
}
```

WebSocket state updates that arrive mid-session must also update the `<select>` element's `selectedIndex`, following the same pattern as slider `value` updates.

---

### Definition of Done

- [x] `CtrlType::Select` added to enum in `StatefulModule.h`
- [x] `ControlDescriptor` extended with `options`, `optionCount`, `ownsOptions` fields; non-Select defaults to `nullptr` / 0 / `false`
- [x] `addControl(uint8_t&, key, options, count)` — static-array form; zero heap; `ownsOptions = false`
- [x] `addControl(uint8_t&, key, "select")` + `addControlValue(label)` — dynamic form; `"select"` uiType required for API consistency; `ownsOptions = true`; generic `uint8_t` overload has explicit min/max (no defaults) to eliminate 3-arg overload ambiguity
- [x] `clearControls()` and destructor free `options` via `freeOwnedOptions_()` only when `ownsOptions == true`
- [x] `getSchema()`: Select case emits `"value"`, `"default"`, `"options"` array
- [x] `getControlValues()`: Select emits index as integer (same as Uint8)
- [x] `setControl()`: Select reuses Uint8 path via `readThrough`/`writeThrough`; value stored as `uint8_t`
- [x] `saveState()` / `loadState()` / `applyPending_()`: Select handled same as Uint8
- [x] `SineEffectModule`: `waveform` select (sine/square/triangle/sawtooth); `wave_()` helper applies chosen shape; static-array form used
- [x] `LinesEffectModule`: `axis` select (all/x/y/z); loop conditionally draws each plane; static-array form used
- [x] Frontend: `<select class="select-input">` rendered for `type == "select"`, `addEventListener('change')` posts index, live WebSocket updates reflected via `select.value`
- [x] CSS: `.select-input` matches `.text-input` styling; light-theme override included
- [x] Tests: 10 new cases in `test_stateful_module.cpp` — registration, schema, setControl, saveState round-trip, hot-reload leak safety, `addControlValue` dynamic form, SineEffect waveform, LinesEffect axis
- [x] 386/386 tests pass (10 new, 1 existing test updated for new SineEffect waveform control)
- [x] `deploy/summarise.py`: ESP32 MD guard added — skips writing `live-results-esp32-*.md` when no current (non-last-good) ESP32 JSON exists, preventing stale ESP32 sections from being rewritten on `all_pc.py` runs
- [x] `deploy/unittest.py`: `run_tee` accepts optional `cwd`; test binary invoked with absolute path
- [x] `tests/test_module_manager.cpp`: auto-pipeline test calls `disableStatePersistence()` before teardown to prevent writing state files to the working directory
- [x] `state/grid1.json`: reset to 16x16x1 (segfault fix: stale 1013x1018x32 values from a previous live-test run with the server started from the wrong directory)

### Result

| Metric | Value |
|--------|-------|
| Unit tests | 386/386 pass (10 new, 1 updated) |
| New control type | `CtrlType::Select` backed by `uint8_t` index; zero DRAM for static-array form |
| New `ControlDescriptor` fields | `options` (4 B), `optionCount` (1 B), `ownsOptions` (1 B) per descriptor |
| `addControl` overloads | Static-array form (zero heap) and dynamic `addControlValue()` form; both require explicit `"select"` uiType |
| Hot-reload safety | `freeOwnedOptions_()` called from `clearControls()` and destructor |
| `SineEffectModule` | New `waveform` select: sine / square / triangle / sawtooth |
| `LinesEffectModule` | New `axis` select: all / x / y / z |
| Frontend | `<select>` element rendered for `type == "select"`; live WS updates applied; CSS styled |
| Schema | `"options"` array emitted by `getSchema()`; `"value"` and `"default"` as integer index |
| PC live tests | All pass; test4 (device discovery) expected FAIL without ESP32 on network |

See [test results](../status/test-results.md) for full pass/fail breakdown.

### Retrospective

**What went well:**
- The `CtrlType::Select` case slots cleanly into every existing switch in `StatefulModule.h` because the backing type (`uint8_t`) is identical to `Uint8`. `readThrough`/`writeThrough`/`applyPending_`/`saveState` all just needed `case CtrlType::Select:` fall-through onto the existing `Uint8` case.
- Static-array form (`addControl(var, key, kArr, N)`) costs exactly 6 bytes of DRAM per descriptor and zero heap — `kArr` and all string literals live in flash. This is the right default for any module with a compile-time-fixed option list.
- The `ownsOptions` flag on `ControlDescriptor` cleanly separates the two ownership modes. `clearControls()` and the destructor both call the same `freeOwnedOptions_()` helper, so hot-reload and final teardown are handled identically.
- Library-provided arrays (e.g. `inline const char* const EMITTER_NAMES[]`) work directly with the static-array overload — no adaptation needed.
- Making `"select"` an explicit uiType argument on the dynamic form (`addControl(var, key, "select")`) aligns it with every other `addControl` overload. The API is now fully consistent: the uiType string is always the third argument, regardless of control type.
- The `summarise.py` ESP32 guard (skip rewriting `live-results-esp32-*.md` when no current ESP32 JSON exists) prevents `all_pc.py` runs from silently overwriting the last good ESP32 status with a stale timestamp.

**What was tricky:**
- `clearControls()` previously just set `controlCount_ = 0` without freeing anything. Adding `freeOwnedOptions_()` there required also calling it from the destructor; overlooking either site would cause a leak on hot-reload or module destruction respectively.
- The `memmove` in `runSetup()` that promotes `enabled_` to index 0 copies `ControlDescriptor` structs byte-for-byte, including `options` pointers. This is safe — the pointers remain valid — but it means two descriptor slots briefly point at the same `options` array. The old slot is immediately overwritten, so there is no double-free risk. Worth understanding before reading this code path.
- `addControlValue()` uses `realloc` on each call. The sprint doc proposed 8-slot pre-allocation; the implementation went with simple realloc instead (simpler code, acceptable since it only runs during `setup()`). Backlogged if profiling ever shows setup-time fragmentation.
- Adding `"select"` as an explicit uiType argument to `addControl(uint8_t&, key, uiType)` required removing the default min/max from the generic `uint8_t` overload to avoid a 3-argument ambiguity. No existing caller relied on those defaults (all passed explicit min/max), so the change was safe.
- A stale `state/grid1.json` with dimensions 1013x1018x32 (written by a previous live-test session that started the server from the project root) caused a segfault on the next run. The `pal::check_alloc` guard correctly blocked the allocation, but the `state/` file survived. Fixed by resetting to 16x16x1. The `all_pc.py` pipeline always starts the server from `deploy/build/pc/{platform}/` so this state is isolated; running the binary from the project root directly can still contaminate the project-root `state/` directory.
- The auto-pipeline unit test (`ModuleManager - auto-creates default pipeline when no modules exist`) did not call `disableStatePersistence()` after its assertions, causing it to write `state/grid1.json` (with default 10x10x1 dimensions) to the project root on every test run. Fixed by calling `disableStatePersistence()` after the assertions, before teardown.

**Complexity estimate:** Medium. The core `StatefulModule.h` changes are straightforward switch-case additions. The non-trivial parts were: ownership lifecycle (`ownsOptions`, `freeOwnedOptions_`), verifying the `memmove` path is safe, and the two waveform implementations (`wave_()` and the `axis` conditional in `LinesEffect`).

**Seeds for future sprints:**
- Proper range-clamping in `setControl()` for Select: clamp submitted value to `[0, optionCount-1]` rather than relying on `uint8_t` truncation. Frontend-submitted values are always valid; REST misuse is the only exposure.
- `addControlValue()` 8-slot pre-allocation: measure whether realloc churn during `setup()` causes fragmentation on ESP32 dev before adding the optimization.
- Other modules with natural discrete parameters: `NoiseEffect2D` blend mode, `RipplesEffect` shape, `MirrorModifier` axis. Each is a one-liner `addControl` + static array addition.

---

## Release 7 Backlog

All items consolidated into the [cross-release backlog](index.md#backlog).
