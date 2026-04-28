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
| No over-the-air firmware update path | Sprint 1 (FirmwareUpdateModule: file + GitHub) |
| No firmware assets on GitHub releases / no nightly build | Sprint 2 (CI release pipeline) |
| No Windows build or release binary | Sprint 3 (Windows build + CI) |
| ESP32-P4 not yet targeted | Sprint 4 (ESP32-P4 target) |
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
| [Sprint 4](#sprint-4) | ESP32-P4 target: `[env:esp32p4]`, P4 CI job, PSRAM and PPA evaluation |
| [Sprint 5](#sprint-5) | Scenario baseline: first hardware `--update-baseline` run; `"extends"` inheritance; wire into `all.py` |
| [Sprint 6](#sprint-6) | Static RAM hardening: per-device `LOG_RING_SIZE`, WiFi buffer tuning, dual `check_alloc` guard |
| [Sprint 7](#sprint-7) | `GET /api/log` frontend panel: WS push of ring buffer entries; collapsible log UI |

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
- [x] `FirmwareUpdateModule` registered in `CoreRegistrations.cpp`; `isPermanent() = true`
- [x] `FirmwareUpdateModule` auto-created by `ensureInfraModules` on first boot (embedded only)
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

- `scripts/list_pio_envs.py` + `deploy/build.py --all-envs`: not needed while only 2 ESP32 envs exist; pick up when Sprint 4 adds ESP32-P4.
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
- Sprint 4 (ESP32-P4) adds a third ESP32 build job; at that point `list_pio_envs.py` becomes worth adding to avoid three copies of the same job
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

## Sprint 4 — ESP32-P4 Target {#sprint-4}

> **Scope:** Add `[env:esp32p4]` PlatformIO environment; verify PSRAM init and PPA availability; evaluate PPA-accelerated blending in `DriverLayer`.

**Deferred from:** Release 5 original scope (listed as "rough ideas" sprint).

### Planned scope

- New `[env:esp32p4]` in `platformio.ini` with correct board, flash, and PSRAM flags.
- CI job: ESP32-P4 compile check (no flash in CI). Sprint 2's `list_pio_envs.py` automatically includes `esp32p4` in release builds once the env is added.
- PPA evaluation: benchmark `DriverLayer` blend with and without Pixel Processing Accelerator; document results.
- If PPA benefit is significant: `pal::ppa_blend()` abstraction; fall back to software blend on other targets.

---

## Sprint 5 — Scenario Baseline and `extends` {#sprint-5}

> **Scope:** Populate `deploy/test/scenario-baseline.json` from a real ESP32 run; add `"extends"` inheritance to scenario files; wire `--compare-baseline` into `deploy/all.py`.

**Deferred from:** Sprint 10 retrospective seeds.

### Planned scope

- Run `deploy/scenario.py --update-baseline` against MM-70BC (ESP32-S3, 211KB free); commit result.
- Implement `"extends"` key: resolve recursively before executing steps, so variant files only contain their delta steps.
- `deploy/all.py`: after live tests, run `deploy/scenario.py --compare-baseline`; fail the step if any metric regresses more than 20%.
- Add `base-pipeline-64x64.json` and `four-layers.json` stress scenarios.

---

## Sprint 6 — Static RAM Hardening for Classic ESP32 {#sprint-6}

> **Scope:** Reduce the permanent `.bss` footprint on esp32dev (no PSRAM) to give module setup more headroom. The 8 KB log ring buffer and WiFi buffer allocation are the two largest tunable levers.

**Identified in:** R6S8 live device analysis (esp32dev free-heap floor ~109 KB, only 19 KB above 90 KB reserve; fragmentation 55%+).

### Planned scope

- Make `LOG_RING_SIZE` a per-device-class compile constant in `platformio.ini`: 4 KB on `esp32dev`, 8 KB on PSRAM boards. Saves 4 KB of static RAM on classic ESP32 with no functional change (ring still holds the most recent N lines).
- Tune WiFi dynamic RX buffer count via `build_flags`: reduce `CONFIG_ESP32_WIFI_DYNAMIC_RX_BUFFER_NUM` from 32 to 16 on `esp32dev`; measure heap delta and verify no packet-drop regression under ArtNet/DDP load.
- Upgrade `pal::check_alloc` to a dual guard: `free_heap_bytes() >= bytes + reserve` AND `max_alloc_bytes() >= bytes`. Surface the failure reason in the log (`"check_alloc: largest block too small"` vs `"check_alloc: reserve violation"`).
- Update MemBoot/MemLive baseline table in docs with post-hardening numbers from MM-C1BC.

---

## Sprint 7 — `GET /api/log` Frontend Panel {#sprint-7}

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
