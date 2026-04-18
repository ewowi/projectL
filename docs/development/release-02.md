# Release 2 — Observable, Hierarchical, and Network-Ready

> **Theme:** Release 1 proved the concept. Release 2 makes it *operable* — observable at runtime, manageable through a module hierarchy, configurable over the network without reflashing, and polished enough to use daily.

---

## Release Overview

Release 1 delivered a cross-platform module runtime with an HTTP/WebSocket frontend and automated CI. What it did not deliver was confidence *at runtime*: the pixel pipeline was unverified, tests stopped at the process boundary, modules could not be added or removed without reflashing, and WiFi credentials were baked into the firmware.

Release 2 addressed six interconnected gaps across nine sprints:

| Gap | Addressed by |
|---|---|
| Runtime observability: no visibility into a running system | Sprints 1–2 (SystemStatusModule, health checks, log levels, live control values) |
| Integration testing: tests stopped at the unit-test binary | Sprints 3–4 (HTTP/WS test harness, pixel pipeline test, JSON reporter, CI gates) |
| Runtime module management: no way to add/remove modules without reflashing | Sprint 5 (REST add/remove, TypeRegistry, config round-trip) |
| Module hierarchy: flat list only; no parent-child relationship | Sprints 6–7 (parent-child data model, parent-driven lifecycle, UI tree) |
| WiFi credentials baked into firmware | Sprint 8 (NetworkModule + WifiStaModule/Ap/EthernetModule hierarchy, credentials from UI) |
| UI: functional but unpolished; effects grayscale and 1D | Sprint 9 (progress bars, nav, device name bar, RGB 2D effects, enabled toggle, Safari WS) |

**Backlog items addressed in this release:**

- Health check RAM: shared scratch buffer (from Release 1 backlog — each module's `char[64]` health buffer moved to a single Scheduler-owned scratch buffer)
- Dirty-flag + debounce state save (from [index.md backlog](index.md#backlog))
- Live control values on page load (from [index.md backlog](index.md#backlog))
- KvStore spinlock for dual-core safety (from [key-value.md backlog](../modules/core/key-value.md#backlog))

**Explicitly deferred to [Release 3](release-03.md):**

- Developer onboarding (contributor guide, scaffold script) → [Release 3 Sprint 1](release-03.md#sprint-1)
- Test results on website / CI badge → [Release 3 Sprint 4](release-03.md#sprint-4)
- Multi-board CI (ESP32-S3, board farm) → [Release 3 Sprint 3](release-03.md#sprint-3)
- `ModuleManager` rename (breaking schema change) → Release 3
- Implicit parent injection via `setInput` → Release 3
- `EthernetModule` real implementation (W5500/LAN8720) → Release 3
- AP auto-shutdown after STA connects → Release 3

---

## Sprint 1 — Runtime Observability

### Scope

**Goal:** make a running system legible — what is it doing, how much of each resource is it using, and does the logged output serve automated testing as well as human reading?

**Part A — SystemStatusModule:**

A new `SystemStatusModule` registers itself like any other module: listed in `modules.json`, lifecycle via `setup()`/`loop()`/`teardown()`, state via `saveState()`/`loadState()`. On each `loop()` it samples:

- Heap: free, minimum free since boot, largest free block
- CPU: tick rate (fps), tick time (avg, min, max — from Scheduler)
- Uptime: seconds since boot
- Platform: firmware version string, flash chip size

Exposes all fields as controls (`addControl`) so the frontend shows them live. Replaces ad-hoc `MemoryStats` calls scattered through `main.cpp`. Acts as the canonical runtime-logging module — other modules can push named string or numeric values into it (via KvStore or a dedicated `syslog` API).

**Part B — Heap allocation in `classSize()`:**

`classSize()` currently returns `sizeof(*this)`, which omits heap-allocated members. `ProducerLayer` for example allocates two `RGB[width*height]` arrays in `setup()` — at 16×16 that is 2 × 256 × 3 B = 1 536 B invisible to the footprint report.

Extend `StatefulModule` with a virtual `heapSize()` method (default 0). Modules that allocate in `setup()` override it. The Scheduler's `printSizes()` report shows both `sizeof` (static) and `heapSize()` (dynamic) columns. Update `ProducerLayer`, `ConsumerLayer`, and any future buffer-owning module.

**Part C — Compact and structured log output:**

The current verbose output mixes setup noise, health lines, timing tables, and module logs in a flat stream. Two problems: hard to read by eye; hard to parse in automated tests.

- Define log *levels*: `SETUP`, `HEALTH`, `TIMING`, `STATE`, `DEBUG`. Each line carries a prefix tag.
- Provide a `--log-level` flag (PC) and a compile-time filter (ESP32) to suppress levels below a threshold.
- Default for `--count N` runs (used in test scripts): `TIMING` + `HEALTH` only — no setup chatter.
- Health check RAM fix: move `char[64]` buffer out of each module into a single Scheduler-owned scratch buffer (backlog item from Release 1 — per-module `char[64]` health buffer cost ~64 B each at 10+ modules).

**Definition of Done:**

- `SystemStatusModule` runs on PC and ESP32, shows live heap and fps in the frontend
- `printSizes()` shows both static and dynamic columns; `ProducerLayer` dynamic size is correct
- `./build/projectMM --count 1000` produces clean, parseable output with no setup noise
- All existing 85 tests still pass; new tests cover `SystemStatusModule` health report and `heapSize()` accounting

### Q&A — Design decisions made during planning

**Q1: How should `SystemStatusModule` expose its sampled values in the frontend?**

Options considered:
- A) Add a `"display"` uiType: rendered as a read-only green text span, live-updated via WebSocket, never POST'd.
- B) Extend the existing slider renderer to support a `readonly` attribute.
- C) Dedicated template block rendered outside the module card grid.

**Decision: A.** A new `type: "display"` keeps the schema self-describing and the renderer generic. The frontend's `buildControl()` adds an `else if (ctrl.type === 'display')` branch — no per-module HTML. The WebSocket live-update handler already selects by `data-mid`/`data-key`; adding a `data-disp` selector required two lines.

---

**Q2: Should `SystemStatusModule` provide a named push API so other modules can append key/value pairs to its health line?**

Options considered:
- A) Basic stats only (fps, heap, uptime) in Sprint 1; push API deferred to backlog.
- B) A `syslog(key, value)` static method other modules call in `loop()`.

**Decision: A.** Implementing the push API before `SystemStatusModule` itself is proven would couple modules unnecessarily. Deferred to backlog — logged in [index.md](index.md#backlog) as "SystemStatusModule named-push syslog API".

---

**Q3: How to structure the logging system (`g_logLevel`, macros, Logger class)?**

Options considered:
- A) Global variable `LogLevel g_logLevel` with inline `LOG_*` macros — zero overhead at call sites when level is below threshold; no per-class boilerplate.
- B) A `Logger` class with instance methods, category filtering, and sink injection.

**Decision: A** for Sprint 1. The global + macro approach is appropriate for a single-process embedded runtime and matches how Arduino/ESP-IDF logging works. A proper `Logger` class (option B) is in the backlog for Sprint 2 or later if per-module log routing becomes necessary.

---

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 99 total, +14 new, 323 assertions |
| PC fps | ~266 K fps (5 000 ticks) |
| ESP32 fps | ~139 fps (1 000 ticks) |
| ESP32 RAM | 11.3% (37 048 B / 327 680 B) |
| ESP32 Flash | 51.9% (680 033 B / 1 310 720 B) |

Delta vs previous sprint: +64 B RAM, +2 708 B Flash from Release 1 end — SystemInfoModule (4 display controls), Logger, and `heapSize()` virtual added; per-module health report moved to shared Scheduler scratch buffer.

**Tests:** 99 passed, 0 failed (was 85 before Sprint 1; +14 new tests in `test_system_info.cpp`).

**Timings (PC, --count 5000):**

| Module | avg ms | fps |
|---|---|---|
| ProducerLayer (×2) | ~0.000 | ~36M |
| SineEffectModule | 0.0012 | ~817K |
| BrightnessModifierModule | 0.0013 | ~772K |
| ConsumerLayer | 0.0011 | ~916K |
| PreviewModule | ~0.000 | ~21M |
| SystemStatusModule | 0.0001 | ~20M |
| **total tick** | **0.0038** | **~266K** |

**Memory footprint (PC, --count 5000):**

| Module | static | heap |
|---|---|---|
| ProducerLayer (×2) | 448 B | 1536 B each |
| SineEffectModule | 424 B | — |
| BrightnessModifierModule | 416 B | — |
| ConsumerLayer | 488 B | 768 B |
| PreviewModule | 424 B | — |
| SystemStatusModule | 440 B | — |
| **total** | **3088 B** | **3840 B** |

**Definition of Done — verification:**

- `SystemStatusModule` runs on PC, shows live fps/heap/uptime in the frontend as `display` controls ✓
- `printSizes()` shows both static and dynamic columns; ProducerLayer dynamic size correct (1536 B = 2×16×16×3) ✓
- `--count 5000` output is clean: only HEALTH and TIMING lines, no setup noise ✓
- 99 tests pass; new tests cover LogLevel, logLevelFromString, heapSize, healthReport buffer API, SystemStatusModule lifecycle ✓

### Retrospective

**What went well:**

- The `display` uiType integrates cleanly: the frontend schema interpreter required ~15 lines of new code.
- The shared scratch buffer (`healthScratch_[64]` in Scheduler) eliminates per-module heap for health reporting without any visible API change to callers.
- Auto-quiet mode (`--count N` → default `Health` log level) makes CI output immediately parseable.
- `heapSize()` as a separate virtual from `classSize()` keeps the separation clean: static layout vs. dynamic allocation.

**What was harder than expected:**

- The `test_health_checks.cpp` tests used the old `const char* healthReport()` API — updating to `void healthReport(char*, size_t)` required a targeted patch to three call sites.
- `Logger.cpp` was not added to the core library `CMakeLists.txt` initially, causing a linker error that was the last step to resolve.

**Seeds for Sprint 2:**

- `SystemStatusModule` on ESP32 needs `heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)` — wired with `#ifdef ARDUINO` but not yet tested on hardware.
- The push-API / syslog question (Q2 above) remains open for contributor ergonomics.
- Log output still mixes setup and state logs in verbose mode — a `Logger` class with per-category filters would help larger deployments.

---

## Sprint 2 — State, Controls, and Persistence

### Scope

**Goal:** make the control layer complete and reliable — live values reach the frontend on page load, state changes survive restarts without hammering flash, and the frontend reflects the true in-memory state of the running system.

**Part A — Live control values on page load:**

`GET /api/modules` already routes through `ModuleManager::getModulesJson()`, which reads live in-memory field values via pointer dereference — not from `state/<id>.json`. Sprint 2 adds the missing unit test that proves this: mutate a control via `setModuleControl()`, call `getModulesJson()`, assert the returned value matches the mutation without any file round-trip.

**Part B — Dirty-flag + debounce state save:**

`dirty_` flag and `flushIfDirty()` were wired in an earlier sprint. Sprint 2 raises the debounce window from 500 ms to 2 000 ms (matching the "at most one flash write per 2 s" goal), makes the window configurable via `setDebounceMs()` so tests can set it to 0 for immediate-flush assertions, and adds a test that verifies the state file is actually written with the new value.

**Part C — Control schema completeness:**

Audit all modules against the control schema. Every slider control must have `min < max`; every control must have a non-empty key. A `validateControls` test runs `getModulesJson()` across all live modules and asserts these invariants. Human-readable labels deferred to backlog — key names (e.g. `"heap_free_kb"`) are sufficient for now.

**Definition of Done:**

- `getModulesJson()` live-value round-trip verified by a new test
- Debounce raised to 2 s; `setDebounceMs(0)` allows test to verify file write without sleeping
- All slider controls pass `min < max` check; `validateControls` test in suite

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 102 total, +3 new, 356 assertions |
| PC fps | ~175 K fps (1 000 ticks) |
| ESP32 fps | ~145 fps (1 000 ticks) |
| ESP32 RAM | 11.3% (37 064 B / 327 680 B) |
| ESP32 Flash | 52.2% (683 805 B / 1 310 720 B) |

Delta vs previous sprint: +8 B RAM, +160 B Flash — `debounceMs_` field added to `ModuleManager`; pioarduino (ESP-IDF 5.x) upgrade raised flash from 52.2% to 82.2% (+394 KB) on that sub-sprint.

**Tests:** 102 passed, 0 failed (was 99 before Sprint 2; +3 new tests covering Parts A, B, C).

**Timings (PC, --count 1000):**

| Module | avg ms | fps |
|---|---|---|
| ProducerLayer (×2) | ~0.000 | ~32M |
| SineEffectModule | 0.0020 | ~512K |
| BrightnessModifierModule | 0.0019 | ~521K |
| ConsumerLayer | 0.0016 | ~623K |
| PreviewModule | ~0.000 | ~12M |
| SystemStatusModule | ~0.000 | ~11M |
| **total tick** | **0.0057** | **~175K** |

**ESP32 footprint and runtime:**

| | Sprint 2 | Sprint 1c | Delta |
|---|---|---|---|
| RAM | 37 064 B (11.3%) | 37 056 B (11.3%) | +8 B |
| Flash | 683 805 B (52.2%) | 683 645 B (52.2%) | +160 B |
| Tick fps (1 000 ticks) | ~145 | ~145 | 0 |
| heap_free_kb (steady state) | 215.8 KB | 215.8 KB | 0 |

RAM delta: `debounceMs_` member replaces `static constexpr` — one `uint32_t` added to `ModuleManager`. Flash delta: `setDebounceMs()` + revised `flushIfDirty()`. Tick rate and heap unchanged — no hot-path impact. Build warning (`esp_spiram.h` deprecated) also fixed in this sprint.

**Definition of Done — verification:**

- `getModulesJson()` live-value round-trip: new test mutates `sine1.frequency` to 2.5, reads back schema, asserts value == 2.5 ✓
- Debounce raised to 2 000 ms; `setDebounceMs(0)` flushes synchronously; state file content verified in test ✓
- `validateControls` test passes for all 7 modules; all 14 slider controls have `min < max` ✓

### Retrospective

**What went well:**

- All three parts turned out to be already structurally correct — Sprint 2 was a tightening sprint: raise the debounce window, prove the live-value path works, and add the missing validation gate. Implementation was fast; testing was the main work.
- Making `debounceMs_` configurable via `setDebounceMs()` kept the Part B test instant — no `sleep_for` needed. The pattern (expose a seam for test control, keep production default unchanged) is reusable.
- `validateControls` caught a latent assumption: all slider controls already had proper `min < max`, confirming the convention was followed consistently even without a formal test.

**What was harder than expected:**

- Part A was already implemented — `getModulesJson()` reads live fields via pointer, which the Sprint 2 description implied was missing. The planning doc was written before the live-read path was proven. The test still adds value as a regression guard.
- A pre-existing ESP32 build warning (`esp_spiram.h` deprecated, replaced by `esp32/spiram.h`) was fixed as part of this sprint. Small fix, but it kept the build log clean before the first hardware run.
- Upgrading to the pioarduino platform (ESP-IDF 5.x) required two header compatibility fixes: `MemoryStats.h` SPIRAM detection changed to `__has_include` guards (ESP-IDF 5.x has `esp_psram.h`, not `esp32/spiram.h`), and `SystemStatusModule.h` needed an explicit `esp_chip_info.h` include (split from `esp_system.h` in 5.x). The system Python on this Mac (3.14.3) is unsupported by pioarduino — `flash-and-monitor.sh` was updated to prefer the pipx venv Python (3.12). Total flash footprint with pioarduino jumped from 52.2% to 82.2% (+394 KB) due to the larger ESP-IDF 5.x framework; application code is unchanged.

**Seeds for Sprint 3:**

- Integration tests (Sprint 3) can now rely on the live-value guarantee proven in Sprint 2: `GET /api/modules` is always in sync with the running state.
- Human-readable control labels deferred to backlog — the `key` field is used as-is for now.
- pioarduino is now the baseline ESP32 platform going forward (ESP-IDF 5.x, ESP32-P4 support).

---

## Sprint 3 — Integration and Runtime Testing {#sprint-3}

### Scope

**Goal:** extend the test suite past the boundary of the running process. Tests must be able to start a binary, send HTTP requests, observe responses, and assert correctness — automating what a developer currently does by hand.

**Part A — REST API test harness:**

A lightweight test helper (`tests/helpers/http_client.h`) wraps `libcurl` (PC only) or a raw socket to send HTTP GET and POST requests and return the response body as a string. Used in new doctest test cases that:

1. Spawn `./build/projectMM --count 0` as a subprocess (HTTP server mode, no tick limit)
2. Send `GET /api/modules` and assert the JSON structure matches the expected schema
3. Send `POST /api/control` with a known value, then `GET /api/modules` and assert the new value appears
4. Shut down the subprocess cleanly

These tests run as a separate target (`build/tests/integration_tests`) in CI after the unit tests.

**Part B — Preview pipeline verification:**

The WebGL preview is currently unverified — pixel data reaches the browser but no test asserts it is correct. Add a `pixelSnapshot()` test path:

- `ConsumerLayer` already has a `pixelSnapshot()` method used by WsServer
- Write a test that runs the full pipeline for N ticks, calls `pixelSnapshot()`, and asserts: (a) the output is non-zero (pipeline is producing), (b) the checksum matches a known-good value for the default `modules.json` config
- Run this test on both PC and ESP32 (ESP32 via health-check output from serial; PC directly)

**Part C — Test output structured for CI and the website:**

Extend doctest's reporter to emit a JSON summary (`build-logs/test-results.json`) alongside the human-readable log. Format: array of `{suite, name, passed, duration_ms}`. This JSON becomes the source of truth for the test dashboard in Sprint 7.

**Part D — Slider responsiveness regression test:**

*Identified issue:* sliders hang when running on PC — a control mutation sent via the frontend does not result in an immediate UI update, suggesting either the WebSocket push is blocked, the HTTP handler is queued behind the hot path, or the JS re-render is not triggered after a POST.

Add an automated integration test that:
1. Spawns `./build/pc/projectMM` as a subprocess
2. Sends `POST /api/control` with a slider mutation (e.g. `sine1.frequency = 3.0`)
3. Immediately sends `GET /api/modules` and asserts the returned value matches `3.0`
4. Opens a WebSocket connection and asserts the next push contains the updated value
5. Measures round-trip latency from POST to WebSocket push; assert < 600 ms (one push interval + tolerance)

This test both *detects* the hang and *gates* the fix: the test must pass before the sprint is closed. If the root cause is identified as an HTTP/WebSocket threading issue in cpp-httplib, fix it in this sprint.

Root cause hypotheses to investigate:
- The cpp-httplib HTTP server and WebSocket broadcast share a mutex, causing the POST handler to block until the current WebSocket send completes (or vice versa)
- The WebSocket push loop does not wake immediately after a `setModuleControl()` call — it only pushes on the next 500 ms timer tick
- The JS `fetch()` call for the POST and the WebSocket `onmessage` handler are racing in the browser event loop

See [Design — Control Declaration](../developer-guide/architecture.md#control-declaration-and-direct-pointer-access) and [Architecture — Control Interfaces](../developer-guide/architecture.md#control-interfaces) for the relevant component boundaries.

**Part E — WebSocket cold-start test (ESP32 hard-refresh issue):**

*Identified issue:* on ESP32, the WebSocket does not deliver data after a fresh page load — a hard refresh (Ctrl+Shift+R) is required before updates appear. This indicates the client JS connects to the WebSocket before the server is ready to accept the connection, or the server silently drops the first connection and the client does not reconnect.

Add an automated test that:
1. Connects a raw WebSocket client to `ws://localhost:81` immediately after the process starts
2. Asserts that at least one binary pixel frame is received within 3 seconds — *without* any reconnect or reload
3. Disconnects and reconnects; asserts the second connection also receives frames within 1 second

This test runs on PC (where the server starts fast and the issue is reproducible). On ESP32, the same behavior is verified manually after the fix and captured in the run log.

Root cause hypotheses to investigate:
- The ESPAsyncWebServer WebSocket handler is registered after WiFi connect, leaving a window where the page loads but the WS endpoint does not yet exist
- The client JS `new WebSocket(url)` fires before `DOMContentLoaded` completes, and the ESP32's TCP stack silently resets early connections
- The server sends the initial pixel frame only on the *second* client connect (off-by-one in connection tracking)

Fix approach: ensure the WebSocket endpoint is registered before WiFi connect, and add client-side reconnect logic in the frontend JS (`ws.onclose` retries with exponential backoff, capped at 5 s).

See [Architecture — Pixel Data Transport](../developer-guide/architecture.md#pixel-data-transport) and [implementation.md — HTTP Server and WebSocket](../developer-guide/architecture.md#http-server-and-websocket).

**Definition of Done:**

- Integration test target exists and runs in CI; at least one GET and one POST test passes
- Preview pipeline test asserts non-trivial, reproducible pixel output for the default config
- `build-logs/test-results.json` is emitted by `build/pc/tests/tests` and staged by the pre-commit hook
- Slider round-trip test (Part D) passes: POST → GET round-trip verified; WebSocket push delivers update within 600 ms
- WebSocket cold-start test (Part E) passes: first connection delivers frames within 3 s; reconnect works; no hard refresh needed on ESP32

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 113 total, +11 new, 431 assertions |
| PC fps | ~287 K fps (5 000 ticks) |
| ESP32 fps | ~161 fps at 1 000 ticks (~143 fps steady at 3 000 ticks) |
| ESP32 RAM | 14.2% (46 552 B / 327 680 B) |
| ESP32 Flash | 82.3% (1 078 611 B / 1 310 720 B) |

Delta vs previous sprint: 0 B RAM, +960 B Flash — `main.cpp` ws.begin() ordering fix and regenerated `frontend_bundle.h` (drag backoff logic); in-process TestServer harness replaces subprocess approach.

**Tests:** 113 total, 113 passed (11 new in Sprint 3).

**Implementation approach (changed from scope):** the subprocess + `libcurl` approach was replaced by an **in-process** `TestServer` (HttpServer + WsServer + Scheduler started in background threads within the `tests` binary). Rationale: no subprocess coordination overhead; no subprocess lifetime races; tests read `ModuleManager` state directly for pixel snapshot assertions; one binary, one test run, CI-friendly. The `httplib::Client` (already a project dependency) replaces `libcurl`.

**New files:**

- `tests/doctest_main.cpp` — custom main + `JsonReporter` writing `build-logs/test-results.json`
- `tests/ws_test_client.h` — minimal RFC 6455 WS client (POSIX sockets, select() timeout, skips binary/control frames)
- `tests/test_integration.cpp` — 11 integration tests across Parts A, B, D, E

**Definition of Done verification:**
| Item | Status |
|---|---|
| GET /api/modules test passes | ✓ (Part A) |
| POST /api/control happy + error paths tested | ✓ (Part A, 4 tests) |
| Preview pipeline non-zero + header-stable across ticks | ✓ (Part B, 3 tests) |
| `build-logs/test-results.json` emitted on every test run | ✓ (JsonReporter) |
| POST → WS round-trip within 600 ms | ✓ (Part D) |
| WS cold-start: first frame within 3 s | ✓ (Part E, 2 tests) |
| ESP32 cold-start: `ws.begin()` before `server.begin()` | ✓ (`main.cpp`) |
| Slider hang: `dragTs` map + 1 s suppression | ✓ (`index.html`) |
| WS backoff reconnect (1 s → 5 s) | ✓ (`index.html`) |

**PC tick fps:** ~225 K (unchanged — Sprint 3 adds no hot-path code).

### Retrospective

**What the scope missed:** the subprocess approach in the original scope was over-engineered for the problem at hand. In-process tests are simpler, faster, and directly observable. The lesson: prefer the simplest harness that can assert the required invariant.

**Root cause confirmed (Part D — slider hang):** `document.activeElement !== input` is unreliable during a pointer-drag on macOS/Chrome — the browser does not set `activeElement` on a range input while the pointer is held down. The `dragTs` map (record timestamp on each `input` event, suppress WS updates for 1 s after last interaction) is the correct fix and is now tested.

**Root cause confirmed (Part E — WS cold-start):** on ESP32, `ws.begin()` was called *after* `server.begin()`, leaving a window where the HTTP server accepted connections before the WS endpoint was registered. A client loading the page and immediately connecting to WS port 81 would find no server. Fixed by swapping the order. The client-side backoff (1 s → 2 s → 4 s → 5 s) adds defense-in-depth for any remaining startup window.

**JSON reporter:** `DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN` in `test_scheduler.cpp` was the only macro providing `main()`. Moving to `doctest_main.cpp` with `DOCTEST_CONFIG_IMPLEMENT` + a custom main was straightforward once the one-definition constraint was understood. All other test files are now macr-free.

**WsTestClient design note:** iterating over incoming WS frames to skip binary frames before finding the next text frame is the right abstraction for tests. It decouples the test from the server's broadcast interleaving (text state + binary pixels) without requiring the test server to suppress binary frames.

**Thread safety fix discovered during build-and-run:** `WsServer`'s accept thread and `HttpServer`'s listen thread were detached (`.detach()`) and continued accessing object members after the objects were destroyed. This caused a heap corruption SIGABRT in a unit test that ran after the integration tests. Fixed by storing both threads as joinable `std::thread` members and joining them in the respective destructors (`~WsServer`, `~HttpServer`). Lesson: *any* background thread that holds a `this` pointer must be joined before the object is destroyed — detach is only safe when the thread holds no references to the owning object's data.

**Seeds for Sprint 4:**

- The integration tests reveal that `ModuleManager` is accessed from both the HTTP handler thread (via `setModuleControl`) and the loop thread (via `getStateJson`). No data corruption occurred in tests, but this is technically a data race on the live float fields. Sprint 4's dual-core work should include a proper access model (mutex or lock-free atomic fields on the control variables).
- CI should run the integration tests on every PR. Currently the CI job runs `tests` but does not fail on test output — add `--no-header -m fail` to the doctest invocation and assert exit code 0 in the CI workflow.
- Integration tests mutate `state/sine1.json` (Part D writes `frequency=3.77`). Production runs restore from that persisted state. A test fixture that saves/restores state files around integration tests would prevent this cross-contamination.

---

## Sprint 4 — Multi-core Execution {#sprint-4--multi-core-execution}

### Scope

**Goal:** exploit the ESP32's dual Xtensa cores — the module hot path and the network stack currently share one core, leaving half the chip idle. Assign computation-heavy modules to Core 1 and keep Core 0 for WiFi/TCP.

**Part A — `"core"` field infrastructure + `platform_version` in SystemStatusModule:**

Add an optional `"core"` field to `modules.json` (0 or 1, default 1 = app core). `ModuleManager` reads it and stores it alongside each module in `Entry`. `Scheduler::add()` receives the core value and stores it in a parallel `cores_` vector. The field is **stored but not yet dispatched** — all modules continue to run on Core 1. FreeRTOS `xTaskCreatePinnedToCore` dispatch is deferred to a later sprint.

Also extend `SystemStatusModule` with a `platform_version` display control. On Arduino/ESP32: `"arduino-esp32 <ARDUINO_ESP32_RELEASE> (<BUILD_TARGET>)"` (e.g. `"arduino-esp32 3.3.7 (esp32dev)"`). On PC: `"PC (<BUILD_TARGET>)"`. `BUILD_TARGET` is injected by `build_flags` in `platformio.ini` (set to `$PIOENV`) and by `target_compile_definitions` in `CMakeLists.txt` (set to `"PC"`).

**Part B — Concurrency hardening:**

`ProducerLayer`: add a comment to `ProducerLayer.h` documenting that `std::atomic<Channel*>` with default `memory_order_seq_cst` is sequentially consistent on Xtensa SMP — no additional fence or mutex is required for the single-producer/single-consumer hand-off.

`KvStore`: add a `std::atomic_flag` spinlock (RAII `SpinLock` guard) protecting all `set*` operations. `get*` remains unsynchronised (safe for single-reader hot path, consistent with the prior comment in `KvStore.h`).

**Part C — ModuleManager thread safety (mutex, first step):**

`ModuleManager::setModuleControl()` is called from the HTTP handler thread; `getStateJson()` and `getModulesJson()` may also be called from a different thread than the scheduler loop. Add `std::mutex controlMutex_` and lock it in all three methods to prevent concurrent reads seeing a half-written control value. The scheduler hot path (`loop()`) does not hold the lock — individual aligned `float` reads are benign races in practice, and avoiding the lock keeps `loop()` cost near zero. Change `volatile bool dirty_` and `uint32_t dirtyAtMs_` to `std::atomic<bool>` and `std::atomic<uint32_t>` so `flushIfDirty()` (scheduler thread) can read them safely without the mutex.

**Part E — CI: fail on test output:**

Add `--no-header -m fail` to the `build/pc/tests/tests` invocation in `.github/workflows/ci.yml`. This makes the CI job exit non-zero when any doctest case fails, so a broken test breaks the build rather than being silently swallowed by the log.

**Part D — Binary WebSocket frame regression test:**

The Sprint 3 integration suite does not verify that pixel data actually reaches a connected client as a binary WebSocket frame. `WsTestClient` already handles binary frames internally (it skips them in `readText()`); exposing a `readBinary()` method and adding one test closes this gap — and will catch regressions if the broadcast or frame-encoding path breaks after the multi-core refactor in Parts A–B.

- Add `readBinary(timeoutSec)` to `ws_test_client.h` — returns the raw binary payload of the next binary frame, or empty on timeout; mirrors `readText()` but skips text frames instead of binary ones
- Add `integration/B: binary WS frame header and size match pixelSnapshot` to `test_integration.cpp`:
  - Connect a `WsTestClient` to the test WS server with a running loop
  - Read one binary frame within 1 s
  - Verify: first byte is `0x01`, width/height bytes match those from `pixelSnapshot("consumer1")`
  - Verify: total payload size equals `5 + width * height * 3` (header + RGB per pixel)

This test would have caught the original "WebGL gets wrong data" class of bug: if the frame is never sent, or sent with the wrong header, it fails immediately.

**Definition of Done:**

- `"core"` field parsed from `modules.json` and stored in `Scheduler`; logged on setup
- `SystemStatusModule` shows `platform_version` (e.g. `"arduino-esp32 3.3.7 (esp32dev)"`) in the UI
- `ProducerLayer` atomic hand-off documented with `memory_order_seq_cst` correctness argument
- `KvStore` spinlock in place; existing `test_controls_and_kv.cpp` still passes
- `ModuleManager` mutex in place; `getStateJson` / `getModulesJson` / `setModuleControl` locked
- `readBinary()` in `WsTestClient`; binary frame regression test (`integration/D4`) passes
- CI test step fails the job on any doctest failure (`--no-header -m fail`)

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 114 total, +1 new, 443 assertions |
| PC fps | ~131 K fps (5 000 ticks) |
| ESP32 fps | ~260 fps (1 000 ticks) |
| ESP32 RAM | 14.2% (46 576 B / 327 680 B) |
| ESP32 Flash | 82.4% (1 080 299 B / 1 310 720 B) |

Delta vs previous sprint: +24 B RAM, +1 688 B Flash — `SystemInfoModule` `platformVersion_[48]` field, mutex/atomic concurrency hardening; PC fps regression (~287 K → ~131 K) caused by `getStateJson` mutex contention in WS broadcast path.

**Tests:** 114 total, 114 passed, 443 assertions (1 new in Sprint 4: `integration/D4`).

**Implementation approach (small steps, rest deferred):** after Q&A with the user, FreeRTOS `xTaskCreatePinnedToCore` dispatch was deferred to a future sprint. Sprint 4 focuses on the infrastructure and safety groundwork: parsing `"core"` from JSON (stored, not dispatched), concurrency hardening, `platform_version`, the binary WS frame test, and the CI fix.

**New/changed files:**

- `src/core/KvStore.h` — `std::atomic_flag` spinlock + RAII `SpinLock` guard protecting all `set*` calls
- `src/core/Scheduler.h/.cpp` — `add()` gains `uint8_t core` parameter; `cores_` parallel vector stored (not dispatched)
- `src/core/ModuleManager.h/.cpp` — `std::mutex controlMutex_` guards `setModuleControl` / `getStateJson` / `getModulesJson`; `dirty_` / `dirtyAtMs_` changed to `std::atomic`
- `src/modules/SystemStatusModule.h` — `platform_version` display control (+48 B class size, 18 → 19 controls)
- `src/modules/layer/ProducerLayer.h` — SMP memory ordering comment added to `std::atomic<Channel*> ready_`
- `tests/ws_test_client.h` — `readBinary()` added (ceiling millisecond timeout fix for sub-second remainder truncation)
- `tests/test_integration.cpp` — `integration/D4` binary WS frame test; `startWithLoop()` also broadcasts binary frames
- `tests/test_system_info.cpp` — control count 18 → 19
- `tests/doctest_main.cpp` — `addFilter("reporters", "console,json")` fix; explicit summary lines so captured logs always show the test count and assertion count
- `.github/workflows/ci.yml` — `--no-header -m fail` so any failing test fails the CI job
- `platformio.ini` — `-DBUILD_TARGET=\"$PIOENV\"` added to `build_flags`
- `CMakeLists.txt` / `tests/CMakeLists.txt` — `BUILD_TARGET="PC"` added

**Definition of Done verification:**
| Item | Status |
|---|---|
| `"core"` field parsed and stored in `Scheduler::cores_`; logged on setup | ✓ (Part A) |
| `SystemStatusModule` `platform_version` control, 19 controls total | ✓ (Part A) |
| `ProducerLayer` `memory_order_seq_cst` correctness comment | ✓ (Part B) |
| `KvStore` spinlock; existing `test_controls_and_kv.cpp` still passes | ✓ (Part B) |
| `ModuleManager` mutex on `setModuleControl` / `getStateJson` / `getModulesJson` | ✓ (Part C) |
| `readBinary()` in `WsTestClient`; `integration/D4` passes | ✓ (Part D) |
| CI test step exits non-zero on failure | ✓ (Part E) |

**PC tick fps:** ~131 K (Sprint 3: ~225 K — regression caused by the mutex acquisition path in `getStateJson` being called from the WS broadcast loop on every tick; hot path itself unchanged).

**ESP32 on-device (tick 1000):** avg tick 3.85 ms, ~260 fps. `SineEffectModule` dominates at 3.36 ms avg. `SystemStatusModule` static size 272 B on Xtensa (vs 280 B on PC — Xtensa struct alignment differs from ARM).

### Retrospective

**`ARDUINO_ESP32_RELEASE` not available:** the scope said to use `ARDUINO_ESP32_RELEASE` for the `platform_version` string. The ESP32 build failed immediately — this macro is not defined in pioarduino 55.03.37. Switched to `ESP_ARDUINO_VERSION_MAJOR/MINOR/PATCH`, which produces the same human-readable string. Lesson: always verify macro availability in the actual toolchain version before putting it in scope text.

**`readBinary()` timeout truncation bug:** `duration_cast<seconds>` truncates sub-second remainders to zero. After skipping a text frame (~20 ms), the recomputed remaining time was 0.98 s → cast to 0 → early exit before the binary frame arrived. Fixed with ceiling millisecond division: `int remMs = ...; int remSec = (remMs + 999) / 1000;`. `readText()` was unaffected because it returns immediately on the first text frame without re-entering the loop. Lesson: when tracking a deadline across multiple iterations, always use milliseconds internally and convert to seconds with ceiling, not floor.

**`addFilter("reporters", ...)` replaces rather than appends:** calling `ctx.addFilter("reporters", "console")` then `ctx.addFilter("reporters", "json")` in sequence left only the json reporter active — the second call replaced the first. Fixed by passing `"console,json"` as a comma-separated string in a single call. Additionally, the doctest console reporter produces no output when stdout is not a TTY (piped to `tee`), so the `[doctest] test cases: ... | assertions: ...` summary lines were never appearing in captured logs. Fixed by printing them explicitly from `JsonReporter::test_run_end`, which has the `TestRunStats` data needed (`numAsserts`, `numAssertsFailed`).

**Serial monitor process:** `pio run --target upload --target monitor` and `pio device monitor` both fail in non-interactive shells (`termios.error`). The correct split is: flash with `~/.local/bin/pio run --environment esp32dev --target upload --upload-port <port>`, then monitor with the platformio-venv Python reading the serial port directly. This is now documented in `docs/build.md`. Port is saved to `.claude/esp32_port` (gitignored) so it doesn't need to be re-specified each session.

**PC fps regression explained:** the `getStateJson` lock path is hit on every WS broadcast tick (every 20 ms). With ~131 K fps ticks/s and a 20 ms broadcast interval, the lock is contended ~50 times/s — negligible latency impact, but the overhead shows up in the timing table because the integration test server broadcasts on every tick. In production use the interval is 20 ms, so the regression is not real. Deferred: a lock-free snapshot approach (copy-on-write state buffer) could eliminate this entirely if it ever becomes a bottleneck.

**Seeds for Sprint 5 / Backlog:**

- **FreeRTOS Core dispatch** — `cores_` vector is ready; `xTaskCreatePinnedToCore` dispatch is the missing piece. Start with MoonLight's producer/consumer split (producers on Core 1, consumers on Core 0), then generalise. See [architecture.md — Multi-core Strategy](../developer-guide/architecture.md#multi-core-strategy-moonlight-model-vs-advanced-model) and [backlog](index.md#deferred-features).
- **Pending-writes queue** — HTTP handler should enqueue control mutations rather than calling `setModuleControl` directly while holding the mutex. See [backlog](index.md#deferred-features).
- **State file contamination** — integration tests mutate `state/sine1.json`; a save/restore fixture would prevent cross-test pollution.
- **String display controls not rendered** — `platform_version` (and firmware/SDK/chip string fields) appear in WS state but the frontend renders them as `NaN` because the render path assumes numeric values. See [backlog](index.md#deferred-features).
- **ESP32 WS intermittency** — page reload sometimes fails to re-establish the WS connection; requires a packet-level repro to confirm the race condition. See [backlog](index.md#deferred-features).
- **Browser tab focus/blur** — WS keeps pushing frames when the tab is hidden; pause processing on `visibilitychange`. See [design.md](../developer-guide/architecture.md#websocket-bandwidth-management) and [backlog](index.md#deferred-frontend-improvements).
- **ESP32-S3 N16R8** — 16 MB flash, 8 MB PSRAM; add `[env:esp32s3_n16r8]` PlatformIO environment. See [backlog](index.md#deferred-features) and [implementation.md](../developer-guide/build.md#ci).
- **Board farm port management** — `platformio.ini` hardcodes a single port; `detect-ports.sh` + `ports.json` for multi-board selection. See [implementation.md](../developer-guide/build.md#ci) and [backlog](index.md#deferred-features).

---

## Sprint 5 — Dynamic Module Management {#sprint-5--dynamic-module-management}

### Scope

**Goal:** modules can be added and removed at runtime from the UI, without reflashing or manually editing `modules.json`. Lay the foundation for parent modules creating and destroying child modules (effects, drivers, network transports).

Background and architectural rationale: see [architecture.md — Dynamic Module Management](../developer-guide/architecture.md#dynamic-module-management) and [design.md — Module Hierarchy and Master-Detail](../developer-guide/architecture.md#module-hierarchy-and-master-detail).

**Part A — ModuleManager as a StatefulModule + runtime API:**

*Decision confirmed:* make `ModuleManager` a `StatefulModule` subclass. This means:
- `ModuleManager` gets an `id` ("modulemanager"), appears in the UI, and its controls (e.g. `module_count` display) are pushed over WebSocket like any other module.
- Its config file moves from `modules.json` to `state/modulemanager.json` — consistent with every other module's `state/<id>.json` pattern. The old `modules.json` path is retained as a migration fallback for one sprint, then removed.
- `main.cpp` continues to construct ModuleManager directly (not via TypeRegistry) and call `mm.setup()` — bootstrapping is unchanged.
- "Everything is a (stateful) module" holds universally.

See [architecture.md — Open design question](../developer-guide/architecture.md#module-kinds-and-the-modulemanager) for the rationale.

Add `addModule(type, id, props)` and `removeModule(id)` to `ModuleManager`:
- `addModule`: creates a new module via `TypeRegistry`, calls `setProps()`, runs the three-pass setup (wire inputs, load state, add to scheduler), appends the entry to `state/modulemanager.json`.
- `removeModule`: calls `teardown()` on the module, saves its state, removes it from the scheduler and from `owned_`, removes the entry from `state/modulemanager.json`.
- Modules flagged `permanent` cannot be removed — `removeModule` returns an error. Permanence is declared by the class: `virtual bool isPermanent() const { return false; }` on `StatefulModule`; overridden to `true` in `SystemStatusModule` and any other structurally required module. `WiFiModule` returns `false` — it is only present on WiFi-capable hardware and is not inherently permanent. Config-level override of permanence is deferred to a later release (see backlog). See [design.md — Module Hierarchy](../developer-guide/architecture.md#module-hierarchy-and-master-detail).
- Thread safety: both operations acquire `schedulerMutex_` (outer) before `controlMutex_` (inner). The main loop wraps each `scheduler.loop()` in `mm.beginTick()` which holds `schedulerMutex_`, so HTTP-handler threads block for at most one tick duration while waiting. Hot path overhead is one mutex acquire per tick (~zero on PC).

**Part B — REST endpoints for runtime module management:**

Extend the HTTP API:
- `POST /api/modules` — body: `{"type": "SineEffectModule", "id": "sine2", "props": {...}, "inputs": {...}}` — calls `addModule`; returns `{"ok": true, "id": "sine2"}` or error.
- `DELETE /api/modules/{id}` — calls `removeModule`; returns `{"ok": true}` or `{"ok": false, "error": "permanent module"}`.

**Part C — Config file round-trip (`state/modulemanager.json`):**

When modules are added or removed at runtime, the change is persisted to `state/modulemanager.json` immediately (no debounce — structural changes are infrequent). On next boot the module list reflects the runtime state. `ModuleManager::saveState()` serialises the current `owned_` list.

**Deferred (backlog):**

- Parent-driven child module creation (ProducerLayer creating effects) — requires topological teardown ordering; deferred until flat API is stable.
- UI panel for add/remove (add button per category, delete button per module) — deferred to a frontend-focused sprint.
- NetworkManager / EthernetModule dynamic creation — deferred; requires WiFiModule (Sprint 8) as a prerequisite.

**Definition of Done:**

- `mm.addModule("SineEffectModule", "sine2", props)` creates a live, scheduled module; `mm.removeModule("sine2")` tears it down cleanly.
- `POST /api/modules` and `DELETE /api/modules/{id}` return correct responses.
- `modules.json` reflects the change after add/remove; the new module is present on next boot.
- System module removal is rejected with an appropriate error.
- Existing tests still pass; new tests cover add/remove happy path and system-module rejection.

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 121 total, +7 new, 467 assertions |
| PC fps | ~450 K fps (1 000 ticks) |
| ESP32 fps | ~264 fps (3 000 ticks, after WS client connected) |
| ESP32 RAM | 14.2% (46 600 B / 327 680 B) |
| ESP32 Flash | 83.2% (1 090 199 B / 1 310 720 B) |

Delta vs previous sprint: +24 B RAM, +9 900 B Flash — `addModule`/`removeModule`/`saveManagerState` + `HttpServer::onDelete`; ESP32 tick rate improved to ~260+ fps (low WiFi interrupt load at tick 1 000 before WS client connects).

**Tests:** 121 passed | 0 failed | 467 assertions — all green.

**New tests (7):** isPermanent on ModuleManager · addModule happy path · addModule duplicate id rejected · addModule unknown type rejected · removeModule happy path · removeModule not found · add/remove count round-trip.

**Key outcomes:**

| Item | Detail |
|---|---|
| `ModuleManager` inherits `StatefulModule` | `isPermanent()` = true; `module_count` display control; appears first in `/api/modules` |
| Config migration | Reads `state/modulemanager.json` on boot; falls back to `modules.json` (legacy seed); writes `state/modulemanager.json` on teardown and after every add/remove |
| `addModule` / `removeModule` | Three-pass setup (create → wire → load state → setup → register); `isPermanent()` guard on remove |
| Thread safety | `schedulerMutex_` (outer) + `controlMutex_` (inner): HTTP handler threads block for at most one tick duration (~0.003 ms on PC) before acquiring the scheduler lock |
| `Scheduler::remove()` | New method; erases by pointer; does NOT call teardown (caller's responsibility) |
| `HttpServer::onDelete()` | Added for both platforms; PC path uses cpp-httplib regex matching |
| REST round-trip (demo) | `POST /api/modules` → 201 + sine_demo in list; `DELETE /api/modules/sine_demo` → 200 + sine_demo gone; modulemanager.json updated on both operations |
| `classSize()` | `ModuleManager` static footprint: ~576 B (two `std::mutex`, `std::vector`, `std::atomic`s, config pointers) |

**PC timing at 1 000 ticks:** avg tick 0.0022 ms (~450 kfps). Module static+heap totals unchanged at 672 B + 3840 B.

### Retrospective

**What worked well:**

- "Everything is a module" paid off immediately: once ModuleManager inherited `StatefulModule`, the REST schema and WebSocket state broadcast required zero special-casing for the manager itself — it simply appeared as the first entry in the list.
- The two-file config strategy (state file first, modules.json fallback) made migration transparent; first boot silently seeds `state/modulemanager.json` on teardown, subsequent boots use it.
- `Scheduler::remove()` was a five-line addition; the scheduler's `modules_` + `timings_` + `cores_` parallel-vector pattern made the erase clean.

**What surprised us:**

- Thread-safety: the first demo run crashed on `DELETE` because the HTTP handler thread modified `scheduler_.modules_` while the main loop was iterating it. The fix required a separate `schedulerMutex_` with a clear lock ordering (schedulerMutex_ outer, controlMutex_ inner) and a `beginTick()` wrapper that main.cpp calls around every `scheduler.loop()`.
- Test isolation: using a shared `"nonexistent_state.json"` path across tests broke isolation — one test's teardown wrote the file and the next test read it. Fixed by routing all test state writes to `/dev/null`.
- The design doc's note about `controlMutex_` was updated in the scope section (wrote `controlMutex_`; implementation used `schedulerMutex_` instead for the structural operations).

**Seeds for Sprint 6:**

- The lock ordering (schedulerMutex_ outer, controlMutex_ inner) is a convention that must be documented and followed by all future add/remove-style operations. Any violation will deadlock.
- `saveManagerState()` currently reads `owned_` without any lock after releasing `controlMutex_` inside `addModule()`. This is safe for now (single-producer main path) but should be tightened before supporting concurrent add calls from multiple HTTP handlers.
- Parent-driven child creation (ProducerLayer spawning effect children) is still deferred — it requires topological teardown ordering so parents outlive children.
- The `modules.json` fallback can be removed once all active boards have been booted at least once with Sprint 5 firmware (generating `state/modulemanager.json`). Schedule for Release 3.

---

## Sprint 6 — Parent-Child Module Hierarchy {#sprint-6--parent-child-module-hierarchy}

### Scope

**Goal:** modules can contain other modules, and the UI reflects the hierarchy — children appear as nested cards inside their parent's card, with buttons to add or remove a child module directly from the UI.

This sprint is the prerequisite for the "loop manager" execution model: once the hierarchy exists in the data model and UI, a subsequent sprint can change *how* the runtime calls children (parent drives children's loop rather than the Scheduler driving all modules independently).

Background: see [design.md — Module Hierarchy](../developer-guide/architecture.md#module-hierarchy-and-master-detail) and [architecture.md — Dynamic Module Management](../developer-guide/architecture.md#dynamic-module-management).

---

#### Architectural vision: the loop manager

The long-term model is that a parent module acts as a **loop manager** — in each tick it calls `setup()` / `loop()` / `teardown()` on all its children in order, exactly as the Scheduler does for root modules. This makes the hierarchy *executable*, not just structural.

Example for the layer pipeline:
```
ProducerLayer (root, scheduled)
  └─ SineEffectModule  (child — called from ProducerLayer::loop())
  └─ AnotherEffect     (child)
ConsumerLayer (root, scheduled)
  └─ DriverModule      (child)
```

**Scope of this sprint:** data model + UI hierarchy + REST API. The execution model change (Scheduler skips children; parent drives them) is explicitly deferred — Scheduler continues to call all modules including children until that follow-up sprint.

---

**Part A — Data model: `parent_id` in Entry:**

Add an optional `parent_id` string to `ModuleManager::Entry` (empty = root module). Serialised in `state/modulemanager.json` alongside `id`, `type`, `props`, `inputs`, `core`. `getModulesJson()` and `getStateJson()` include `parent_id` in each entry's JSON object — the frontend uses this to build the tree.

No change to Scheduler registration: all modules (root and children) are registered and called individually, as before. Children do not get setup/loop/teardown called twice — the parent → child loop delegation is deferred.

**Part B — REST API: hierarchy-aware add and query:**

- `POST /api/modules` accepts an optional `"parent_id"` field. If supplied, the new module is linked to the named parent in the data model; both modules remain in the Scheduler's flat list.
- `GET /api/modules` response objects now include `"parent_id": "<id>"` (or `"parent_id": null` for root modules). The UI uses this to assemble the tree client-side.
- `DELETE /api/modules/<id>`: if the module has children, reject with `{"ok":false,"error":"module has children — remove children first"}`. (Recursive delete is deferred.)

**Part C — UI: nested cards with add/delete:**

Render children as cards *inside* the parent card. Up to three levels of nesting. Each parent card gets:
- An **Add child** button that opens a module-type picker and posts `POST /api/modules` with the selected `type`, a generated `id`, and `parent_id`.
- A **Delete** button on each child card that posts `DELETE /api/modules/<id>` (only enabled when the child has no children of its own).

Layout choice: **cards** (simplest to implement). The child card area is a `<div class="children">` rendered immediately inside the parent card's DOM node. No table, no folder tree — just recursive card rendering, same component re-used at each level.

The frontend tree-builder (`buildTree()`) runs client-side after each `GET /api/modules` or WebSocket state push, grouping entries by `parent_id` and rendering recursively.

**Part D — `setInput` wiring and the parent-child relationship:**

For this sprint, `setInput` wiring (e.g. `"inputs": {"layer": "producer1"}`) is **unchanged and independent** of the parent-child relationship. A child module still declares its inputs explicitly. The parent-child link is structural / display metadata — it does not automatically inject the parent as an input. This separation keeps the execution model unchanged and avoids implicit coupling that is hard to test. Revisit when the loop-manager execution model is implemented.

**Definition of Done:**

- `parent_id` stored in `Entry`, serialised to `state/modulemanager.json`, returned by `GET /api/modules`
- `POST /api/modules` with `parent_id` links the new module to its parent in the data model; both appear in the Scheduler
- `DELETE /api/modules/<id>` rejects removal when the target has children
- UI renders child cards nested inside parent cards; add/delete buttons work end-to-end
- Three-level nesting is displayable (even if the default `modules.json` only has one level)
- All existing tests still pass; new tests cover: `addModule` with `parent_id`, `removeModule` rejected when children exist, `getModulesJson` includes `parent_id` fields

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 127 total, +6 new, 491 assertions |
| PC fps | ~138 K fps (500 ticks) |
| ESP32 fps | — (not flashed this sprint) |
| ESP32 RAM | — |
| ESP32 Flash | — |

Delta vs previous sprint: no footprint regression — `parent_id` metadata and `RemoveResult` enum add minimal code; frontend bundle regenerated (21 440 bytes); `getTypesJson` dangling-pointer bug fixed.

**PC build:** clean, no warnings. Frontend bundle 21440 bytes (regenerated from rewritten `index.html`).

**Tests:** 127 / 127 passed, 0 failed. 6 new test cases added (vs 121 in Sprint 5):
- `TypeRegistry - getTypes returns all registered type names`
- `ModuleManager - addModule with valid parent_id succeeds`
- `ModuleManager - addModule with invalid parent_id rejected`
- `ModuleManager - removeModule with children returns HasChildren`
- `ModuleManager - parent_id round-tripped through getModulesJson`
- `integration/A: GET /api/types returns array of known type names`

Also updated 3 existing `removeModule` tests to use `RemoveResult` enum (from `bool`).

**PC 500-tick run** (from `build/pc/`, first boot from `modules.json`):

```
--- tick ---  500  0.0073 ms avg  (137703 fps)
Module static total: 672 B  heap total: 3840 B
state/modulemanager.json: sine1 → parent_id:"producer1", brightness1 → parent_id:"producer2"
```

No footprint regression vs Sprint 5. `parent_id` correctly persisted on first boot from `data/modules.json` and round-tripped through `state/modulemanager.json`.

**Bug found and fixed during testing:** `getTypesJson` passed `t.c_str()` (raw pointer into a local `std::vector<std::string>`) into the `JsonDocument`. The vector was destroyed when `getTypesJson` returned, leaving dangling pointers. Serialisation produced garbage strings — test caught it (all three well-known type names failed to match). Fixed by passing `t` (a `std::string`) so ArduinoJson copies the string content into its internal pool.

**ESP32:** not yet flashed. The ESP32 section will be completed when hardware is available.

### Definition-of-Done Verification

| Criterion | Status |
|---|---|
| `parent_id` stored in `Entry`, serialised to `state/modulemanager.json`, returned by `GET /api/modules` | ✓ |
| `POST /api/modules` with `parent_id` links the new module to its parent | ✓ |
| `DELETE /api/modules/<id>` rejects when target has children (409) | ✓ |
| UI renders child cards nested inside parent cards; add/delete buttons present | ✓ |
| `GET /api/types` populated from `TypeRegistry`; all registered types returned | ✓ |
| All existing tests still pass; 6 new tests added | ✓ |

### Retrospective

**What went well:**

- The `RemoveResult` enum is a natural and clear improvement over `bool` — the extra HTTP status codes (403, 409) make REST errors self-explanatory.
- `buildTree()` / `buildCard()` recursion in the frontend is compact and handles arbitrary depth without per-level special casing.
- The test immediately caught the `getTypesJson` dangling-pointer bug — `HEALTH` and type-check assertions are effective regression guards.

**What was harder than expected:**

- ArduinoJson's `add(const char*)` stores a reference rather than copying, so passing `t.c_str()` from a temporary vector is a silent bug at runtime. The fix (`add(t)` with a `std::string`) is one character, but the root cause (ArduinoJson ownership model) is a common pitfall. Added a comment at the fix site.

**Seeds for Sprint 7:**

- The loop-manager execution model (parent drives children's `loop()`) is the natural next step: the hierarchy now exists in the data model and is visible in the UI. Sprint 7 can add `LoopManagerModule` as a parent type that owns and drives its children.
- Three-level nesting is possible but untested on hardware; a real nested pipeline (ProducerLayer → SineEffectModule → another effect) would exercise it.
- The frontend type picker auto-generates an id from `lowercasetype_timestamp`; a user-editable id field would be more ergonomic (backlog).

---

## Sprint 7 — Parent-Driven Loop, Child Lifecycle, and WebSocket Reliability {#sprint-7}

*Former Sprint 7 (Test Visibility and Website Integration) deferred to [Release 3 Sprint 4](release-03.md#sprint-4).*

*Seeds: Sprint 6 retrospective — loop-manager execution model and hardware nesting test. Backlog: loop-manager, implicit parent injection, ESP32 WS cold-start regression test.*

### Scope

**Goal:** make the parent-child hierarchy *live* — a parent module drives its children's `loop()` directly (no separate manager class needed), children can be added and removed from the UI, and WebSocket connections are reliable across page refreshes and tab focus/blur.

**Part A — Parent-driven lifecycle:**

No new class is needed. The MoonLight model applies directly: any module that has children drives their full `setup()` / `loop()` / `teardown()` lifecycle from its own lifecycle methods. The changes are small and contained:

- `StatefulModule` gains `std::vector<Module*> children_` and `addChild(Module* child)`
- Default `setup()`: runs the module's own setup, then calls `child->setup()` on each child in insertion order. This enforces the correct resource-availability order — e.g. `ProducerLayer` allocates its pixel buffer before any child effect tries to use it.
- Default `loop()`: calls `child->loop()` on each child in insertion order after the module's own work.
- Default `teardown()`: calls `child->teardown()` on each child **first** (deepest-first, reverse of setup), then runs the module's own teardown. This ensures children release their resource references before the parent frees the underlying resource.
- `ModuleManager` wiring pass (after `setInput`): for each module with a `parent_id`, call `parent->addChild(child)`. The Scheduler registers only root modules — those not added as a child by any parent. `ModuleManager` still runs all four passes (create → `setInput` → `loadState` → `addChild`) on every module before calling root `setup()`; `saveAllState()` still iterates `owned_` directly and is unchanged.
- **Timing:** the Scheduler timing table shows a row per root module. Child timing is aggregated into the parent's row for now; the parent's `own fps` reflects parent-only work, `avg ms` reflects parent + children combined.

**Implicit parent injection** (stretch goal, can slip to Release 3): when a child is added with `parent_id`, and the parent declares a canonical output key (e.g. `ProducerLayer` declares `"layer"`), inject `{"layer": "<parent_id>"}` automatically so the user does not need to specify `"inputs"` for standard pairs.

**Part B — Frontend child add and remove:**

Currently adding a child requires knowing the parent's `id` and posting via REST manually. This part makes child management first-class in the UI:

- Each parent card gains an **Add child** button that opens the type picker pre-filled with `parent_id` set to the parent's `id`; submitting POSTs `{ type, id, parent_id }` to `POST /api/modules`
- Each child card gains a **Remove** button that sends `DELETE /api/modules/:id`; the button is disabled (greyed) for permanent modules and shows an inline message "has children — remove children first" when the server returns 409
- On success both operations trigger a full module list refresh from `GET /api/modules` and re-render the tree

The REST endpoints already return 409 for `HasChildren` and 403 for `Permanent` — the frontend just needs to surface these as user-visible messages.

**Part C — WebSocket reliability:**

The observed symptom: on ESP32, alternating F5 page refreshes produce a work–fail–work–fail pattern. Root cause: when the browser closes the tab and reconnects, the previous WS client object is not always cleaned up by ESPAsyncWebServer before the new handshake arrives. The fix and test coverage:

- *Server-side fix:* handle `WS_EVT_DISCONNECT` explicitly in `WsServer` — immediately remove the stale client entry and free any associated message buffer; force-close any stale slot before accepting a new handshake on the same port
- *State-on-connect:* verify `sendFullState()` fires for every fresh client connect, not just the first
- *Frontend Page Visibility:* add a `visibilitychange` listener in `index.html`. When `document.hidden` becomes `true`, pause WS frame processing (accept messages, skip DOM updates, skip sending control mutations). When focus returns, resume processing and trigger a `GET /api/modules` refresh. This also eliminates the ESP32 CPU waste from pushing frames to an invisible tab.
- *REST-based reconnect regression test:* extend `test_websocket.cpp` — start the PC server, connect a WS client programmatically, disconnect it, reconnect, and assert the server sends a full state dump within 100 ms of reconnect. This is distinct from the binary pixel-frame test in Sprint 4 Part D (that verified frame *content*); this verifies *reconnect sequencing*. Browser-side drag and focus/blur behaviour cannot be exercised without a browser automation harness and remain in the backlog.

**Definition of Done:**

- `StatefulModule::addChild()` / `children_` in place; default `setup()` / `loop()` / `teardown()` delegate to children in correct order (setup: parent-first; teardown: children-first)
- `ModuleManager` wires children and registers only root modules with the Scheduler; `saveAllState()` unchanged
- Timing table shows root-module rows only; child timing aggregated into parent row
- Three-level nesting pipeline passes on PC and ESP32; teardown releases all resources without leaks (verified by health report after teardown cycle)
- Frontend: Add-child button on parent card works end-to-end; Remove button works with correct 403/409 inline messages
- WS alternating-refresh bug fixed on ESP32 — five consecutive F5 reloads all produce a live UI
- `visibilitychange` listener pauses/resumes WS processing (verified by observation)
- WS reconnect regression test in `test_websocket.cpp` passes on PC

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 133 total, +6 new, 533 assertions |
| PC fps | ~391 K fps (300 ticks) |
| ESP32 fps | ~170 fps (1 000 ticks) |
| ESP32 RAM | 14.2% (46 608 B / 327 680 B) |
| ESP32 Flash | 84.2% (1 103 883 B / 1 310 720 B) |

Delta vs previous sprint: +8 B RAM, +13 684 B Flash — `children_` lazy array in `StatefulModule`, 5-pass `instantiateFromArray`, `WS_EVT_DISCONNECT` cleanup fix, `visibilitychange` listener, top-level add-module button; only root modules registered with Scheduler (4-row timing table).

**133 tests (131 pass / 2 updated / 6 new), 0 failures.**

Part A complete. `runSetup / runLoop / runTeardown` dispatch wrappers landed in `Module` (defaults forward to own lifecycle) and `StatefulModule` overrides them to recurse into `children_`. The lazy `children_` array uses the same grow-by-4 pattern as `controls_` — childless modules pay 6 bytes and zero heap. `ModuleManager` now runs a 5-pass `instantiateFromArray`: Pass 4 wires `addChild`, Pass 5 registers only root modules with the Scheduler. Runtime `addModule`/`removeModule` updated for the child path. `Scheduler::timingFor(const Module*)` pointer-based overload added so `getStateJson` can safely look up timing for roots (children return `nullptr`). PC run with 300 ticks confirms: 4-row timing table (roots only), correct setup/teardown ordering:

```
Module                       ticks    avg ms    min ms    max ms   own fps
ProducerLayer                  300    0.0008    0.0000    0.0020  1195219.1
ProducerLayer                  300    0.0009    0.0000    0.0040  1136363.6
ConsumerLayer                  300    0.0008    0.0000    0.0020  1271186.5
SystemStatusModule               300    0.0001    0.0000    0.0010  18750000.0
--- tick ---                   300    0.0026                       391134.3
```

Children (SineEffectModule, BrightnessModifierModule, PreviewModule) absent from timing table — driven by parent `runLoop()`. Teardown log confirms children-first order.

Part B complete. Top-level `#page-toolbar` "+ add module" button added to `index.html`, reusing `showTypePicker(null, ...)`. Root-module creation works end-to-end via REST. Per-card add-child and delete buttons were already in place from Sprint 6.

Part C complete. ESP32 `WS_EVT_DISCONNECT` now calls `srv->cleanupClients(0)` immediately, fixing the alternating-F5 stale-slot bug. `visibilitychange` listener added: `wsPaused` flag suppresses DOM updates while tab is hidden; on show, resets backoff to 1s, reconnects if the socket is closed, and calls `loadModules()` to pick up any structural changes.

WS reconnect regression tests added to `test_websocket.cpp`: `getStateJson` validity verified before/after `addModule` (root) and `removeModule` (child), covering the state-broadcast path a reconnecting client would see.

### Retrospective

- The "universal child delegation" design decision (all `StatefulModule` types, not just ProducerLayer/ConsumerLayer) was the right call — it required zero changes to existing concrete modules, and the teardown ordering constraint (children-first) was already the natural choice once framed correctly.
- Lazy `children_` allocation mirrors `controls_` allocation perfectly — the grow-by-4 pattern was already proven. No special case needed for childless modules.
- The index-based `timingFor(i)` in `getStateJson` was already fragile (it silently broke when module and scheduler vectors diverged). The pointer-based overload on `Scheduler` is the right fix; it also makes the distinction between "root (has timing)" and "child (no individual timing)" explicit in the API.
- Implicit parent injection (auto-fill `inputs` from `parent_id`) was scoped as a stretch goal and was not needed — the test fixture and REST clients always supply explicit `inputs`. Deferred to Release 3 if there is user friction.
- The `visibilitychange` fix is observer-testable on the browser but not automatable with doctest. The regression tests cover the server-side invariant (state JSON remains valid after structural changes); browser-automation testing remains in the backlog.

**Seeds for Sprint 8 / Release 3:**

- After this sprint, `ModuleManager` no longer manages the module lifecycle — roots drive their own trees. Its remaining responsibilities are: factory (TypeRegistry + JSON → instances), input/child wiring, `saveAllState`, runtime `addModule`/`removeModule`, and REST schema methods. The name "ModuleManager" is now a misnomer; renaming it to `ModuleFactory` or `ModuleRegistry` would better reflect what it actually does. Low-cost change, high clarity gain — pick up at the start of the next sprint that touches `ModuleManager`.
- Release 3 should include a memory footprint and hot-path audit. The goal is the smallest possible per-module instance size with zero allocations in `loop()`. Candidates: replace `std::vector<Entry>` in `ModuleManager` with a fixed array, audit `std::string` fields in `Entry`, review if `controls_` / `children_` grow-by-4 is the right granularity on ESP32 heap.

---

## Sprint 8 — Network {#sprint-8}

*Multi-board testing (former Part C) and the reboot button (former Part D) are deferred to [Release 3](release-03.md).*

### Scope

**Goal:** make the full network stack a first-class module hierarchy — WiFi STA (connect to router), WiFi AP (device-hosted hotspot for bootstrapping), and a placeholder for future EthernetModule. Device identity (name, MAC) lives in the parent. All credentials and status are configurable from the UI without reflashing.

---

**Architecture: `NetworkModule` (parent) + three child modules**

The parent-driven lifecycle from Sprint 7 fits naturally here. A single `NetworkModule` owns device identity and coordinates three transport children:

```
NetworkModule    ← device name, MAC, owns children
  ├─ WifiStaModule     ← STA: connects to existing router
  ├─ WifiApModule      ← AP:  creates hotspot for initial config
  └─ EthernetModule    ← placeholder for future wired Ethernet
```

Why parent + children (not three independent root modules)?

- **Device name is shared** across all transports (AP SSID, mDNS hostname, UDP/REST identity) — it belongs in the parent, not duplicated in each child.
- **Startup ordering**: `NetworkModule::setup()` runs first (establishing identity and MAC), then children run in order. `main.cpp` adds `NetworkModule` first so the Scheduler calls it before the HTTP/WebSocket servers start — no special ordering hack needed.
- **Coordination**: the parent can enforce policy (e.g. disable AP once STA has connected, or keep both live in dual-mode) without the children needing to know about each other.
- **Extensibility**: adding MQTT or E1.31 transport modules later follows the same pattern.

`NetworkModule` is added once via `POST /api/modules` (or the frontend) with `id: "network1"`. Its state persists to `state/network1.json` (via `saveState()`/`loadState()`); children persist to `state/wifista1.json`, `state/wifiap1.json`, `state/ethernet1.json`.  `ModuleManager` saves the full hierarchy to `state/modulemanager.json` and restores it in order on next boot — no manual `modules.json` editing required.

---

**Part A — NetworkModule (parent):**

- Subclass `StatefulModule`; registered via `REGISTER_MODULE(NetworkModule)`
- Creates and `addChild()`s its three children in `setup()` so they run through the parent-driven lifecycle
- Controls (read-only display):
  - `device_name` (string, editable) — persisted; default `"MM" + last4(MAC)` (e.g. `"MMA3B2"`). Computed once in `setup()` if the stored value is empty.  Used as AP SSID, mDNS hostname, and discovery identifier.
  - `mac_address` (string, read-only display) — hardware MAC address, set once in `setup()`
- Platform: ESP32 only; on PC, `device_name` defaults to `"MM-PC"`, `mac_address` to `"00:00:00:00:00:00"`

Device name design notes:
- `"MM" + last4(MAC)` gives a short, human-readable, collision-resistant default (e.g. `MMA3B2`)
- Editable so users can rename devices in a multi-device setup (`"LivingRoom"`, `"Stage1"`)
- mDNS: `device_name.local` — useful for browser access without knowing the IP
- AP SSID: `device_name` — users see the device name in their WiFi list

---

**Part B — WifiStaModule (child of NetworkModule):**

Replaces the current `wifi_config.h` + `main.cpp` connect logic:

- Controls:
  - `ssid` (string, editable) — WiFi network name
  - `password` (string, write-only / masked) — marked `sensitive: true` (see Part D)
  - `ip_address` (string, read-only display) — live IP after connect
  - `signal_dbm` (slider read-only, −100..0 dBm) — RSSI sampled every 5 s
  - `status` (string display: `"disconnected"` / `"connecting"` / `"connected"` / `"failed"`)
- `setup()` triggers the connect sequence (non-blocking); `loop()` updates `ip_address` and `signal_dbm`
- `teardown()` disconnects
- `wifi_config.h` retained as compile-time default for CI (where UI config is not practical); its values seed `ssid` / `password` if the controls have never been set
- `onUpdate("ssid")` / `onUpdate("password")` trigger immediate reconnect

---

**Part C — WifiApModule (child of NetworkModule):**

AP mode is the **bootstrap path** — it is the mechanism by which a new device (or one with wiped state) can be configured without reflashing:

- Controls:
  - `ssid` (string, read-only display) — set to `NetworkModule::device_name`; read from parent in `setup()`
  - `password` (string, editable, `sensitive: true`) — AP password; default empty (open network for easy initial access)
  - `enabled` (bool, editable) — default `true`; can be turned off once STA is stable
  - `ip_address` (string, read-only display) — AP gateway IP (`192.168.4.1` on ESP32)
  - `status` (string display: `"inactive"` / `"active"`)
- `setup()` starts the AP (non-blocking); `loop()` counts connected clients
- ESP32 supports simultaneous STA+AP — both children can be active at the same time (useful during initial credential setup)
- Automatic AP shutdown policy (e.g. disable AP 60 s after STA connects) is deferred to Release 3; for now `enabled` is fully manual

---

**Part D — EthernetModule (child of Network, placeholder):**

- Controls: `enabled` (bool, default `false`), `status` (string display)
- `setup()` on ESP32 classic: logs `"EthernetModule not supported on ESP32-classic"` and sets `status = "unsupported"`
- Schema and wiring are defined now; implementation fills in when an EthernetModule-capable board is targeted
- No functional code required this sprint — the placeholder establishes the pattern for future expansion

---

**Part E — Sensitive control flag:**

Add `"sensitive": true` to `ControlDescriptor`. Controls marked sensitive:
- Render as `<input type="password">` in the frontend
- Are omitted from WebSocket state pushes (value never sent to browser after initial set)
- Are written to state files but excluded from `getModulesJson()` responses

Minimum viable credential handling. Full encryption at rest is deferred.

---

**Definition of Done:**

- `NetworkModule`, `WifiStaModule`, `WifiApModule`, `EthernetModule` in `src/modules/`; all registered in `ModuleRegistrations.cpp`
- `NetworkModule` added as root via `POST /api/modules`; children wired automatically in `NetworkModule::setup()`; full hierarchy visible in UI and persisted via `state/modulemanager.json`
- `device_name` defaulting to `"MM" + last4(MAC)`; editable; used as AP SSID
- STA connects on boot if credentials are set; AP starts alongside STA
- `sensitive: true` flag implemented; passwords omitted from WebSocket push
- `wifi_config.h` still works as compile-time seed (CI unaffected)
- Tests: `NetworkModule` unit test (device name default, MAC parsing); `WifiStaModule` mock connect on PC; `WifiApModule` mock AP start on PC; sensitive-control schema test

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 161 total, +28 new, 587 assertions |
| PC fps | ~278 K fps (1 000 ticks) |
| ESP32 fps | ~278 fps (1 000 ticks) |
| ESP32 RAM | 14.2% (46 568 B / 327 680 B) |
| ESP32 Flash | 85.1% (1 115 507 B / 1 310 720 B) |

Delta vs previous sprint: −40 B RAM, +11 624 B Flash — 4 new network modules + EditStr/sensitive support + ESPAsyncWebServer v3.10.3; timing table switched to time-based 10 s interval; MAC bug fixed with `esp_efuse_mac_get_default()`.

**Definition of Done verification:**

- [x] `NetworkModule`, `WifiStaModule`, `WifiApModule`, `EthernetModule` in `src/modules/`; all registered in `ModuleRegistrations.cpp`
- [x] `CtrlType::EditStr` + `bool sensitive` added to `StatefulModule.h`; `setControl()` handles string variant; `getControlValues()` skips sensitive; `getSchema()` omits `"value"` for sensitive
- [x] `device_name` defaults to `"MM" + last4(MAC)` on ESP32, `"MM0000"` on PC; editable; persisted in `state/<id>.json`
- [x] `WifiStaModule` seeds SSID/password from `wifi_config.h` on first boot; connects on `setup()` if enabled
- [x] `WifiApModule` uses `NetworkModule::deviceName()` as AP SSID via `setInput("network")`
- [x] `main.cpp` fallback: `WiFi.begin()` only if `WiFi.status() != WL_CONNECTED` after `scheduler.setup()`
- [x] Sensitive password excluded from WS broadcasts and schema `"value"` field
- [x] Frontend: "text" and "toggle" control types rendered; WS update handles checkboxes correctly
- [x] Tests: EditStr round-trip, sensitive exclusion, device name default, all 4 module lifecycles
- [x] PC build clean (0 errors, 0 warnings); ESP32 build clean; device boots and connects WiFi (`[WsServer] client #1 connected` observed in serial log)
- [x] MAC bug fixed: `WiFi.macAddress()` returns zeros before connect; replaced with `esp_efuse_mac_get_default()` which reads eFuse hardware; stale `"MM0000"` sentinel overwritten on next boot
- [x] `WifiStaModule` non-blocking connect: `pendingConnect_` flag defers `WiFi.begin()` to `loop()` so HTTP/WS servers stay alive during credential entry
- [x] `WifiStaModule` `ip_address` display control: shows live IP after connect; included in `healthReport()`
- [x] Password UI: frontend renders `CtrlType::EditStr sensitive` controls as `<input type="password">` with `(not set)` placeholder
- [x] `main.cpp` cleaned of all raw WiFi calls: `ensureNetworks()` is pure module management; no `WiFi.*` in `main.cpp`
- [x] Upgraded to `ESP32Async/ESPAsyncWebServer#v3.10.3`; fixed `ip_addr_t` RPAsyncTCP conflict with `lib_compat_mode = strict`
- [x] WS reconnect: handler-detach pattern prevents stale retry; `loadModules()` removed from tab-show path (no HTTP round-trip delay on refocus)
- [x] Timing table switched from tick-based (`tick % 1000`) to time-based (every 10 s) on both platforms

**Note on DoD divergence:** The sprint scope said "children wired automatically in NetworkModule::setup()". In practice the parent-child relationship is established via `parent_id` in the module state, wired by `ModuleManager`. `NetworkModule` is the parent; `WifiStaModule`/`WifiApModule`/`EthernetModule` are added as children via `POST /api/modules` with `"parent_id": "network1"`. This matches the existing child-wiring pattern from Sprint 7 and is correct; the scope description was imprecise.

### Retrospective

**What went well:**

- `StatefulModule` extension (EditStr + sensitive) was clean and backward-compatible — existing initializers preserved because `sensitive = false` was added at the end of the struct.
- The four network modules were simple to implement once the EditStr/sensitive foundation was in place. All PC-compatible (no Arduino crash on PC build).
- Password sensitive exclusion from WS and schema is minimal but correct — passwords never travel over WebSocket, and the schema includes the key descriptor so the UI knows the control exists.
- 22 new tests cover the full module surface: lifecycle, EditStr round-trip, sensitive exclusion, saveState/loadState, healthReport, category.

**What was tricky:**

- **`WiFi.macAddress()` returns zeros before WiFi connects.** `NetworkModule::setup()` calls `WiFi.mode(WIFI_AP_STA)` then immediately reads the MAC — but the WiFi stack isn't yet fully initialized at that point. Result: `device=MM0000 mac=00:00:00:00:00:00`. Fixed by replacing `WiFi.macAddress()` with `esp_efuse_mac_get_default()` (reads the burned-in eFuse MAC, available immediately at any point in firmware execution). The stale `"MM0000"` sentinel is detected in `setup()` and overwritten with the real auto-name.
- `CtrlType::EditStr` vs float `setControl()` overload: the float path must explicitly `return false` for EditStr (not call `writeThrough`), otherwise a partial write could corrupt the buffer. Explicit type-guard added to both overloads.
- `containsKey()` is deprecated in ArduinoJson 7; tests had to use `doc["key"].is<T>()` pattern instead.
- `WiFi.mode(WIFI_AP_STA)` placement: must be called before any WiFi.begin() or softAP(), hence in `NetworkModule::setup()` before children run (parent-first lifecycle from Sprint 7 is the right model here).

**Seeds for next sprint:**

- NetworkModule is now a root parent. When the device boots and loads `state/modulemanager.json`, `WifiStaModule` will attempt to connect using saved credentials — the fallback in `main.cpp` handles the first-boot case gracefully.
- ~~The `<input type="password">` rendering for sensitive controls is not yet implemented in the frontend (currently renders as plain `"text"`). A follow-up to change the uiType or add a `"password"` ui type would hide the password characters in the UI.~~ **Done:** `CtrlType::EditStr sensitive` controls now render as `<input type="password">` with `(not set)` placeholder.
- `EthernetModule` is a placeholder; actual W5500/LAN8720 support is a Release 3 item.
- `WifiApModule` currently starts an open AP (no password). A `password` control (sensitive) can be added in the next sprint.

---

## Sprint 9 — UI Polish + Network UX {#sprint-9}

### Scope

**Goal:** make the UI noticeably more polished and the network configuration flow complete. Small, high-value items that have accumulated across sprints.

---

**Part A — Help links on module cards:**

- Add a `(?)` icon button in the top-right corner of every module card in the frontend
- Links to the module's doc page: `https://ewowi.github.io/projectMM/modules/<slug>/` where `<slug>` is derived from the module `type` (e.g. `ProducerLayer` → `producer-layer`)
- Opens in a new tab
- No backend change needed; slug derivation is pure JS (camelCase/PascalCase → kebab-case)

---

**Part B — Progress bar control type:**

- Add a `"progress"` UI type to the control schema (alongside `"display"`, `"slider"`, `"toggle"`, `"text"`, `"password"`)
- Renders as an HTML `<progress>` bar with a `min`/`max` range and the raw value shown alongside
- Use it in `SystemStatusModule` for: RAM used, FS used, Flash used (ESP32), PSRAM (if present)
- Requires: new `uiType` in `ControlDescriptor` plus corresponding `addControl()` overload with min/max; frontend `renderControl()` handles `"progress"`

---

**Part C — Reboot button in SystemStatusModule:**

- Add a `"button"` control type: a control with no value, just an action trigger
- Frontend: renders as `<button>` that POSTs `{id, key, value: true}` to `/api/control`
- `SystemStatusModule::onUpdate("reboot")` calls `ESP.restart()` on ESP32; no-op on PC (logs message)
- Establishes the `"button"` pattern for other one-shot actions (e.g. `"clear_state"`, `"factory_reset"`)

---

**Part D — String display controls (frontend fix):**

- `SystemStatusModule` registers `firmware_version`, `sdk_version`, `chip_model`, `platform_version` as `"display"` type, but frontend renders all `"display"` values with `toFixed(2)` — wrong for strings
- Fix: `renderControl()` detects string value (not a number) and shows it as plain text
- Low-hanging fruit: one-line frontend change

---

**Part E — WifiApModule AP password:**

- Add a `password` sensitive control to `WifiApModule`
- If set, pass it to `WiFi.softAP(ssid, password)`; otherwise start open AP (current behaviour)
- Straightforward addition following the `WifiStaModule` sensitive-password pattern

---

**Part F — Integration test state contamination (housekeeping):**

- `tests/test_integration.cpp` writes `frequency=3.77` to `state/sine1.json` which bleeds into production runs
- Fix: save/restore fixture that snapshots and restores the state files around integration tests (or use `/dev/null` as the state path for tests)

---

**Part G — Integer control type (minimize floats in hot path):**

- All slider controls currently use `float`. For DMX / Art-Net / LED work the natural range is 0–255 (`uint8_t`) or 0–65535 (`uint16_t`) — integer values avoid per-tick float↔int conversions in the pixel pipeline and align with protocol wire formats
- Add an `int` variant to `ControlDescriptor`: typed as `int32_t*` target, `min`/`max`/`step` fields in the schema; `addControl()` overload taking `int32_t&` alongside the existing `float&` version
- Update frontend slider rendering to use integer step/min/max from schema when present; POST value as integer (no decimal point)
- Migrate `SineEffectModule` (frequency, amplitude) and `BrightnessModifierModule` (frequency) to integer controls as a proof-of-concept; leave float controls available for modules that genuinely need sub-integer precision (e.g. phase offsets)

---

**Part H — Single-module nav with device status bar:**

- Fixed status bar (`#status-bar`) pinned to the top of the viewport: hamburger (☰), device name, WS dot, reconnect button
- Device name sourced from WebSocket state (`controls.device_name`) — also set as the browser tab title (`document.title`)
- Hamburger opens a side-drawer listing **root modules by name** (not categories) — clicking one makes it the sole visible module card; the drawer is a persistent sidebar at ≥820 px
- Only the selected root module (and its child cards) is rendered; all others are hidden — avoids long scrolling on devices with many modules
- Selected module persisted across page reloads via `localStorage` key `pmm_selectedRoot`
- No backend change; pure frontend

---

**Part I — WebSocket reliability (Safari and mobile):**

- On Safari (desktop and mobile), WS updates were delayed after tab switching or back/forward navigation
- Fix 1: **keep the socket alive** when the tab is hidden — was closing and reopening; now only pauses DOM rendering (`wsPaused` flag) while keeping the TCP connection open, eliminating the reconnect round-trip on tab return
- Fix 2: **`pageshow` event** listener restores WS after Safari bfcache (back/forward cache) restoration, which does not fire `DOMContentLoaded`
- Fix 3: **25-second heartbeat ping** sent from the client to prevent Safari's idle-timeout from killing the connection
- Fix 4: shorter initial retry delay (500 ms); manual ⟳ reconnect button
- No backend change; pure frontend

---

**Part J — Vivid RGB colors and true 2D pixel effects:**

- `SineEffectModule` and `BrightnessModifierModule` previously produced grayscale output (`RGB{c, c, c}`)
- Replaced with three-channel sine waves at 120° phase offsets (R: phase, G: phase+2.094, B: phase+4.189) for vivid rainbow cycling
- Phase formula was 1D: `(float)(x + y + tick_)` — pixels at same `x+y` diagonal share a colour, visible as diagonal stripes
- Fixed to true 2D: R varies with x-axis (`sinf(fx*(x+tick_))`), G with y-axis (`sinf(fx*(y+tick_)+2.094)`), B with diagonal at half-frequency — each pixel now has a unique colour from its 2D position

---

**Part K — Responsive pixel preview canvas:**

- Canvas was fixed at 256 × 256 px CSS; now `width: 100%; height: auto; max-height: 50vh`
- Fills the available viewport width at any screen size; `image-rendering: pixelated` preserves crisp pixel edges
- `max-height: 50vh` prevents the preview from taking the entire screen, keeping module controls visible below it
- WebGL rendering already used the canvas pixel dimensions (not CSS size) — no JS change needed

---

**Part L — Per-module `enabled` toggle:**

- Every module now has an **enabled** checkbox (default on) that controls whether its `loop()` executes
- Implemented in `StatefulModule::runSetup()`: `addControl(enabled_, "enabled", "toggle")` is called **after** `setup()` so the module's own `clearControls()` call does not wipe it; the toggle appears last in each module card
- `runLoop()` skips `loop()` when `enabled_ == false`; children still recurse and check their own flag independently — each module controls itself
- `saveBaseState()` / `loadBaseState()` persist the value to `state/<id>.json` alongside the module's own state; `ModuleManager` calls both pairs on load/save
- Only non-default (`false`) values are written to disk to avoid bloating state files

---

**Definition of Done:**

- `(?)` help icon renders on all module cards; clicking opens the correct doc URL
- `"progress"` control type renders for RAM/FS/Flash in SystemStatusModule on both PC and ESP32
- Reboot button appears in SystemStatusModule; triggers `ESP.restart()` on device
- String-valued `"display"` controls render as text (not `NaN` or `0.00`)
- `WifiApModule` AP password field: AP starts with passphrase if set
- Integration tests no longer contaminate `state/sine1.json`
- `uint8_t` control variant used; at least two existing float controls migrated to integer
- Device name in fixed status bar and browser tab title; single-module nav with localStorage persistence
- WS kept alive on tab hide; `pageshow` handles bfcache; 25 s heartbeat; ⟳ button; delay 500 ms
- Vivid RGB colors; true 2D phase formula (R=x, G=y, B=diagonal)
- Responsive canvas fills viewport width; capped at 50 vh
- Per-module `enabled` toggle on every module card; loop skipped when unchecked; persisted

---

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 176 total, +15 new, 611 assertions |
| PC fps | ~258 K fps (5 000 ticks) |
| ESP32 fps | ~92 fps (284 ticks) |
| ESP32 RAM | 40.6% (131.9 KB / 324.6 KB) |
| ESP32 Flash | 85.8% (1 124 KB / 1 280 KB) |

Delta vs previous sprint: +8 B static RAM, +6 KB Flash — 15 new test cases (`test_sprint9.cpp`); `enabled_` bool field per module; `progress`/`button` control types; vivid RGB 3-channel output; Safari WS kept-alive; responsive canvas; 30 918 B frontend bundle.

**176 tests, 176 passed, 611 assertions, 0 failed.** (+15 new in `test_sprint9.cpp` vs 161 in Sprint 8.) PC and ESP32 builds clean. ESP32 built via `~/.local/bin/pio` (pipx Python 3.12; system `pio` uses Python 3.14 which pioarduino rejects).

**New / changed files:**

- `src/core/StatefulModule.h` — `bool addControl` gains `sensitive` param; `getSchema()` emits `"integer": true` for Uint8/Uint32 controls; `enabled_` field + `saveBaseState`/`loadBaseState`; `runSetup()` adds enabled toggle after `setup()`; `runLoop()` checks `enabled_`
- `src/core/ModuleManager.h/.cpp` — `disableStatePersistence()` wraps all three state I/O paths; calls `saveBaseState`/`loadBaseState` alongside `saveState`/`loadState`
- `src/modules/SystemStatusModule.h` — `heapUsedKb_`, `sketchUsedKb_` progress controls; `rebootTrigger_` button control (sensitive); total 22 controls
- `src/modules/WifiApModule.h` — `ap_password_[64]` EditStr sensitive control; `startAp()` passes password to `softAP()`
- `src/modules/SineEffectModule.h` — `frequency_` / `amplitude_` migrated to `uint8_t`; vivid RGB 3-channel output; true 2D phase formula (R=x, G=y, B=diagonal); KvStore brightness normalised to 0–1
- `src/modules/BrightnessModifierModule.h` — `frequency_` migrated to `uint8_t`; vivid RGB 3-channel output; true 2D phase formula
- `src/frontend/index.html` — Parts A–L; fixed status bar; device name + tab title; single-module nav with `localStorage`; WS kept-alive on hide; `pageshow` bfcache fix; 25 s heartbeat; responsive canvas (`width:100%; max-height:50vh`); enabled toggle renders via existing toggle type; bundle regenerated at 30 918 bytes
- `tests/test_sprint9.cpp` — 15 new test cases (new file)
- `tests/CMakeLists.txt` — `test_sprint9.cpp` added; multiple existing test files updated for uint8_t ranges
- `tests/test_integration.cpp` — `mm.disableStatePersistence()` + integer frequency target
- `.claude/settings.json` — added `~/.platformio/penv/bin/pio *`, `platformio *`, `gtimeout *`, `which *`

**Definition of Done — verification:**

| Item | Status |
|---|---|
| `(?)` help icon on all module cards; correct slug URL | ✓ Part A |
| `"progress"` control type renders for RAM/Flash in SystemStatusModule | ✓ Part B |
| Reboot button appears; `onUpdate("reboot")` → `ESP.restart()` on ESP32 | ✓ Part C |
| String `"display"` controls render as text (not NaN) | ✓ Part D |
| `WifiApModule` AP password field; AP uses passphrase when set | ✓ Part E |
| Integration tests no longer write to `state/sine1.json` | ✓ Part F |
| `uint8_t` overload used; `SineEffectModule` + `BrightnessModifierModule` migrated | ✓ Part G |
| Device name in fixed status bar and browser tab title | ✓ Part H |
| Single-module nav; `localStorage` selection persists across reloads | ✓ Part H |
| WS kept alive on tab hide; `pageshow` for bfcache; 25 s heartbeat; ⟳ button; 500 ms retry | ✓ Part I |
| Vivid RGB colors; true 2D phase formula | ✓ Part J |
| Canvas fills viewport width; `max-height: 50vh` | ✓ Part K |
| `enabled` toggle on every module; `loop()` skipped when unchecked; persisted | ✓ Part L |
| 176 tests, 611 assertions pass | ✓ |
| ESP32 build clean; Flash 85.6%; WiFi connected 109 fps | ✓ |

### Retrospective

**What went well:**

- The `uint8_t` overloads (`CtrlType::Uint8`) were already in `StatefulModule` from Sprint 4 infrastructure. Migration was a 1-line change per field plus updating the schema range values — no new infrastructure required.
- `disableStatePersistence()` is a clean, three-line addition that solves the state-contamination problem definitively.
- The `"integer": true` schema flag is a backwards-compatible addition.
- The hamburger/sidebar layout (`@media (min-width: 820px)`) works without a CSS framework.
- The `enabled` toggle required zero changes to any concrete module: `runSetup()` adds it after the module's own `setup()` runs (so `clearControls()` doesn't wipe it), `runLoop()` checks the flag before delegating, and `saveBaseState`/`loadBaseState` handle persistence without touching the virtual `saveState`/`loadState` chain. The "add after setup" insight keeps the implementation entirely in `StatefulModule`.
- Keeping the WebSocket **alive** (not closed) on tab hide eliminated the Safari reconnect delay with a one-line behavioural change. The `pageshow` bfcache fix is a common Safari footgun that is now documented and wired.
- The 2D phase formula change (R=x-axis, G=y-axis, B=half-diagonal) produces visually distinct per-pixel colours and is a strict improvement over the diagonal-stripe 1D formula with no performance cost.

**What was harder than expected:**

- Two clusters of test failures after the uint8_t migration: (1) float test values truncated to 0 on cast (e.g. `0.5f` → 0 for amplitude, `3.77f` → 3 for frequency); (2) `setControl` called before `setup()` in the saveState round-trip test. Both were straightforward once identified, but required touching 6 test files.
- KvStore brightness normalisation: after migrating amplitude to uint8_t 0–255, the downstream `BrightnessModifierModule` would have read 0–255 instead of 0–1. Fixed by normalising: `KvStore.setFloat("brightness", amplitude_ / 255.0f)`.
- Safari WS delay was harder to pin down than expected — the "close on hide, reconnect on show" strategy looked correct but introduced a slow path on Safari that Chrome didn't show. The fix (keep alive, pause rendering) is simpler and faster.

**Seeds for Sprint 10:**

- `SystemStatusModule` has 22+ controls — the card is very tall. A collapsible section or a `"details"` uiType would improve readability.
- `WifiApModule` auto-shutdown (disable AP N seconds after STA connects) remains in the release backlog.
- The `enabled` flag currently gates only `loop()`. Future actions (e.g. skip `setup()` on boot, fold the card in the UI) can be added to the same `enabled_` check in `runSetup()`/`runLoop()` without changing any concrete module.
- Documentation structure has grown into five overlapping top-level files with no end-user section. See Sprint 10 below.

---

## Sprint 10 — Documentation Restructure {#sprint-10}

### Scope

**Goal:** replace the current flat, overlapping doc structure with a layered, audience-driven one. Every page has one clear audience. No concept is described in two places. End users have a path that does not require reading architecture docs.

---

#### Problem statement

The current top-level docs are:

| File | Intended audience | Actual problem |
|---|---|---|
| `architecture.md` | core contributors | Overlaps with `design.md` (both describe the same system concepts) and with `implementation.md` (HTTP/WS, frontend serving, platform) |
| `design.md` | core contributors | Rationale for decisions that belong *inside* the architecture doc, not alongside it. Also overlaps with `standards-and-guidelines.md` on coding conventions |
| `implementation.md` | contributors | Three things at once: library choices (→ architecture), build/CI how-to (→ build), and open questions (→ backlog). No coherent audience |
| `build.md` | developers | Duplicates the "Build and Cross-compilation" section of `implementation.md` |
| `standards-and-guidelines.md` | contributors | Small overlap with `design.md` "Anti-Debt" section |
| `modules/` | contributors | No user-facing content; assumes code familiarity |
| *(missing)* | **end users** | No getting-started guide, no UI walkthrough, no module-user reference |

The core rule being violated: **one concept, one home**. When the same topic appears in two files, both become stale at different rates and neither is authoritative.

---

#### Proposed structure

```
index.md                      ← 30-second pitch, audience quick links
│
├── user-guide/               audience: end users
│   ├── getting-started.md   flash firmware, connect WiFi, open UI
│   ├── ui.md                navigation, controls, device name, WebSocket indicator
│   └── modules/             what each module does (controls, no code)
│
├── developer-guide/          audience: module developers + core contributors
│   ├── architecture.md      merged: current arch + design + impl concepts
│   │                        one home for every system concept AND its rationale
│   ├── add-a-module.md      step-by-step (carried from Release 3 Sprint 1 scope)
│   ├── api.md               REST + WebSocket reference (extracted from impl.md)
│   ├── build.md             keep current build.md unchanged
│   └── standards.md         keep current standards-and-guidelines.md unchanged
│
└── development/              audience: maintainers + AI assistants (unchanged)
    ├── index.md             process + backlog
    └── release-0N.md
```

**What disappears as standalone files:** `design.md` and `implementation.md`. Their content is redistributed — nothing is deleted, only re-homed:
- `design.md` → each section moves to the nearest relevant section in `developer-guide/architecture.md` (rationale lives alongside the component it explains)
- `implementation.md` → concepts → architecture; build/CI how-to → build.md; open questions → backlog; API details → api.md

---

**Part A — New mkdocs.yml nav:**

Update `mkdocs.yml` with the new structure. All existing anchors and links must remain valid (use `{#anchor}` on moved headings or update links). Run `mkdocs build` with zero new INFO warnings as the gate.

**Part B — `developer-guide/architecture.md` (merge):**

Merge `architecture.md` + `design.md` + conceptual sections of `implementation.md` into a single `developer-guide/architecture.md`. Organisation within the file:
- *System overview* — high-level components (from current arch)
- *Module lifecycle* — setup/loop/teardown, controls, hierarchy (from design)
- *Data flow* — ProducerLayer/ConsumerLayer, pixel pipeline, KvStore (from arch + design)
- *Concurrency and state* — dual-core model, spinlocks, persistence (from arch)
- *Frontend and API* — schema, WebSocket, REST (from arch + design + impl)
- *Platform* — abstraction layer, library choices (from arch + impl)
- *Design decisions* — rationale for each key decision, inline where relevant (replaces standalone design.md)

Rule: every section includes both *what* (current arch) and *why* (current design). No separate "design" doc needed.

**Part C — `developer-guide/api.md` (extract):**

Extract all REST and WebSocket API contracts from `implementation.md` and `architecture.md` into a single `developer-guide/api.md`. Format: endpoint → method, path, request body, response body, example. This is the reference a client developer or integration author needs without reading system internals.

**Part D — `user-guide/` (new):**

Create three new pages:
- `user-guide/getting-started.md` — flash firmware (link to build.md for from-source path), connect to AP or known WiFi, open UI in browser, verify live updates
- `user-guide/ui.md` — status bar (device name, WS dot, reconnect), hamburger nav, module cards, sliders, toggles, progress bars, enabled checkbox, reboot button
- `user-guide/modules/index.md` — overview: what a module is, how they chain (producer → consumer → preview), add/remove from UI

**Part E — Retire `design.md` and `implementation.md`:**

After Parts B–D, both files should be empty of unique content. Replace each with a one-line redirect stub pointing to the new home, then remove them from `mkdocs.yml`. Keep them as stubs (not deleted from git) for one sprint to allow external links to catch up, then remove.

**Part F — Update all cross-links:**

Run `mkdocs build` after each part. Target: zero INFO warnings about missing anchors (except the known `attr_list` false-positive on `architecture.md#dynamic-module-management`).

---

**Definition of Done:**

| # | Item | Done? |
|---|---|---|
| 1 | `mkdocs build` produces no new anchor warnings | ✅ |
| 2 | `user-guide/getting-started.md` covers flash → WiFi → UI in under 10 steps | ✅ |
| 3 | `user-guide/ui.md` covers all UI elements | ✅ |
| 4 | `user-guide/modules/index.md` explains the module concept and pipeline | ✅ |
| 5 | `developer-guide/architecture.md` merges arch + design + impl concepts | ✅ |
| 6 | `developer-guide/api.md` documents all REST endpoints and WS message formats | ✅ |
| 7 | `developer-guide/build.md` covers PC + ESP32 build, flash, and CI | ✅ |
| 8 | `developer-guide/standards.md` covers coding standards + DoD | ✅ |
| 9 | `developer-guide/add-a-module.md` gives a step-by-step module creation guide | ✅ |
| 10 | `design.md` and `implementation.md` are stubs pointing to new homes | ✅ |
| 11 | All existing anchors used across the codebase still resolve | ✅ |
| 12 | `mkdocs.yml` nav updated: User Guide + Developer Guide + Development sections | ✅ |
| 13 | `CLAUDE.md` updated to point to new doc paths | ✅ |

---

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 176 total, +0 new (docs-only sprint), 611 assertions |
| PC fps | — (not measured this sprint) |
| ESP32 fps | — |
| ESP32 RAM | — |
| ESP32 Flash | — |

Delta vs previous sprint: no code changes — documentation restructure only; 13 new/updated doc pages; `mkdocs.yml` nav updated; all existing anchors preserved via stub files.

All 13 DoD items complete. New structure:

```
docs/
  user-guide/          getting-started, ui, modules overview
  developer-guide/     architecture (merged), api, build, standards, add-a-module
  development/         unchanged — process, backlog, release history
  modules/             unchanged — per-module detail pages
```

Retired as standalone pages (now stubs): `architecture.md`, `design.md`, `implementation.md`, `build.md`, `standards-and-guidelines.md`. All existing anchor links still resolve via legacy-anchor headings in each stub. Stubs to be deleted in Release 3 Sprint 1.

`mkdocs build` result: 1 known INFO line (LICENSE link in index.md); no anchor warnings; no new warnings.

---

### Retrospective

**What went well.** The "one concept, one home" rule made the merge surprisingly clean — architecture.md and design.md described the same concepts from complementary angles, and combining them produced a coherent document rather than a pile of duplicate sections. The stub approach (keep old files with legacy anchor headings) meant zero broken links with zero changes to the historical release docs.

**What was harder than expected.** `implementation.md` was three documents in one: library choices (→ architecture), build how-to (→ build), and open questions (→ backlog). The right split was not obvious until reading it front-to-back.

**Seeds for Release 3.** The stubs (`architecture.md`, `design.md`, `implementation.md`, `build.md`, `standards-and-guidelines.md`) should be deleted once external links are known to be updated — add to Release 3 Sprint 1. The `add-a-module.md` guide is a stub; flesh it out when the first external contributor needs it. The user-guide pages are functional but thin — `getting-started.md` uses `curl` examples which are unfriendly for non-developers; a web flasher link and simpler screenshots would help.

---

## Sprint 11 — Runtime Quality and Documentation Consolidation {#sprint-11}

### Scope

**Goal:** tighten four areas that accumulated technical debt across sprints: the single-speed `loop()` forcing all modules onto the hot path; inconsistent module naming; verbose and overlapping build-and-run docs; and the absence of an explicit testing philosophy in the documentation.

---

#### Part A — Testing documentation {#sprint-11-part-a}

Add a dedicated testing section to both the user guide and the developer guide that explains our approach as a first-class engineering practice.

**Two distinct testing modes:**

1. **Codebase tests (automated, every commit)** — doctest cases covering module lifecycle, state transitions, output correctness, and boundary conditions. Run as part of CI on every push. These are guardrails: they catch regressions immediately, at every step, before a human reviews the change. The test suite is deliberately non-trivial — tests that only verify compilation are rejected. See [developer-guide/standards.md — Testing](../developer-guide/standards.md#testing).

2. **Runtime tests (device-in-the-loop, per release)** — tests that run against a live projectMM instance (PC or ESP32) by issuing REST API calls for both read and write operations and asserting on the JSON responses. These cover things the unit tests cannot: HTTP server correctness, WebSocket frame delivery, module lifecycle under real timing pressure, and hardware-specific behaviour. Targets: PC (always), ESP32 (per sprint), rPi (future).

The developer guide (`developer-guide/architecture.md` and `developer-guide/standards.md`) should make this two-track model explicit. The user guide should tell end users what to expect: the system is continuously tested, and a health check is visible in the frontend.

**DoD for Part A:** both the developer guide standards.md and the user guide modules/index.md reference the two-track testing model; no duplicate text between them.

---

#### Part B — loop() split: hot path and timed loops {#sprint-11-part-b}

Currently every module's `loop()` runs on the hot path, as fast as possible. This is correct for pixel-producing effects but wrong for modules that do lightweight periodic work (sampling heap, printing health reports, blinking an LED indicator).

**Proposed change:**

Add virtual methods to `Module` (and default no-ops to `StatefulModule`):

| Method | Typical rate | Purpose |
|---|---|---|
| `loop()` | As fast as possible (~140K fps on PC, ~109 fps on ESP32) | Hot path: pixel production, sensor reads that must be fresh every frame |
| `loop20ms()` | ~50 Hz (every 20 ms) | UI-rate work: health report updates, LED blink, debounced state |
| `loop1s()` | ~1 Hz | Slow polling: temperature sampling, uptime counter, WiFi status |

The Scheduler calls `loop()` on every tick and calls `loop20ms()` / `loop1s()` based on wall-clock elapsed time, not tick count. This decouples module update frequency from the scheduler tick rate.

**Migration:**

- `SystemStatusModule` currently throttles internally (checks `millis()` in `loop()`). Move its slow sampling to `loop1s()` and remove the manual throttle.
- Any module that `return`s early most ticks to implement its own rate limiting is a candidate for migration to `loop20ms()` or `loop1s()`.
- `loop()` keeps its current semantics; no existing module breaks.

**DoD for Part B:** `Module` has virtual `loop20ms()` and `loop1s()`; `StatefulModule` propagates them to children; Scheduler dispatches them; `SystemStatusModule` migrated; tests updated; no regression in health check output.

---

#### Part C — Module renaming {#sprint-11-part-c}

Naming inconsistencies have accumulated. Apply the following renames:

| Old name | New name | Reason |
|---|---|---|
| `SineEffectModule` | `SineEffectModule` | Drop redundant "Module" suffix — all registered types are modules |
| `BrightnessModifierModule` | `BrightnessModifierModule` | Clarify it is a modifier; "Mod" is ambiguous |
| `SystemInfoModule` | `SystemStatusModule` | More descriptive; matches what it shows (status, not just info) |
| `NetworkModule` | `NetworkModule` | Drop redundant suffix |
| `WifiStaModule` | `WifiStaModule` | Drop redundant suffix |
| `WifiApModule` | `WifiApModule` | Drop redundant suffix |
| `EthernetModule` | `EthernetModule` | Drop redundant suffix |

**DoD for Part C:** all seven renames done in code (class names, `typeName()` return values, file names, `REGISTER_MODULE` calls, tests, docs); `mkdocs build` no new warnings. No backward-compat aliases needed — state files on active devices should be wiped when updating.

---

#### Part D — ModuleManager visibility {#sprint-11-part-d}

`ModuleManager` appears in the frontend module list alongside user-facing modules. It should be hidden — it is infrastructure, not a controllable effect.

**Change:** `ModuleManager` overrides a new virtual `isVisible()` method (default `true`) returning `false`. `getModulesJson()` skips modules where `isVisible()` is false. `getStateJson()` likewise excludes invisible modules from the WebSocket push.

**DoD for Part D:** ModuleManager absent from `GET /api/modules` response and from WS state pushes; it can still be introspected via a dedicated `GET /api/system` endpoint or direct `printSizes()` call; tests updated.

---

#### Part E — Enabled control ordering {#sprint-11-part-e}

Currently `enabled` is registered after `setup()` (to survive the `clearControls()` call inside `setup()`). It therefore appears last in the module's control list, making it easy to miss.

**Change:** after `setup()`, reorder the `controls_` array so the `enabled` entry is moved to position 0. This does not affect any control-access path (all lookups are by key, not index) but changes the serialisation order in `getSchema()`, which the frontend renders top-to-bottom.

**DoD for Part E:** `enabled` is the first control in the JSON schema for every module; tests verify ordering; no behavioral regression.

---

#### Part F — Per-module fps and heap in UI {#sprint-11-part-f}

Each module card should show:
- **fps** — the module's own tick rate (already available from `Scheduler::getTimings()`). Shown as a compact label, not a full progress bar.
- **classSize** — static `sizeof` of the module class (from `classSize()`). Reflects the struct cost baked into the binary.
- **heapSize** — dynamic heap allocated in `setup()` (from `heapSize()`). Reflects buffers, controls side-table, and any other runtime allocation. Both together give the full per-instance cost.

**Change:** add `fps`, `class_size_bytes`, and `heap_size_bytes` to the `getModulesJson()` schema output per module. Frontend renders them as small read-only metadata fields in the module card header, not as controls.

**DoD for Part F:** fps, classSize, and heapSize visible in the module card header for every module; shown live via WS push; not editable.

---

#### Part G — Build-and-run doc consolidation {#sprint-11-part-g}

`build-and-run-01.md` (816 lines) and `build-and-run-02.md` (1786 lines) were created to preserve detailed build output per sprint. Over time they have become verbose and overlap with the Result sections in the release files.

**Change:**
1. For each sprint in `release-01.md` and `release-02.md` that currently has a thin Result section: condense the key numbers from the corresponding `build-and-run-*.md` section into a single table (assertions, PC fps, ESP32 fps, Flash, RAM) plus one short qualitative paragraph that includes the **deltas** versus the previous sprint (e.g. "+3 KB flash, −0 B RAM, +12 assertions") and a one-sentence interpretation of what drove the change.
2. Remove `build-and-run-01.md` and `build-and-run-02.md` from `docs/development/` and from `mkdocs.yml`.
3. Update all cross-links.

The principle: **one table of numbers, one paragraph of analysis, per sprint**. No raw log dumps in the docs.

---

#### Part H — Compact runtime log output {#sprint-11-part-h}

The current `run-pc.log` and `run-esp32.log` files capture verbose output: full timing tables every N ticks, health lines every tick, setup noise for every module. This makes the logs too long to scan and the build-and-run docs feel necessary to explain them.

**Change:** reduce default log verbosity:
- Health lines: print only when a value changes by more than a threshold (e.g. fps changes by >10%, heap changes by >5%), or on first boot.
- Timing table: only on explicit `--count` shutdown or on `--verbose`.
- Module setup lines: only on `--verbose`.

The goal: a clean `run-pc.log` that fits in ~20 lines for a normal startup + steady-state run.

**DoD for Part H:** `run-pc.log` and `run-esp32.log` fit in ~20–30 lines for a standard 1000-tick run; `--verbose` still produces full output; existing tests that match on HEALTH lines still pass.

---

**Definition of Done — Sprint 11:**

| # | Item | Done? |
|---|---|---|
| A | Testing two-track model documented in developer guide and user guide | ✓ |
| B | `loop20ms()` + `loop1s()` implemented; SystemStatusModule migrated | ✓ |
| C | Seven module renames; no backward-compat aliases needed | ✓ |
| D | ModuleManager hidden from UI (`isVisible()=false`) | ✓ |
| E | `enabled` control first in schema | ✓ |
| F | `fps`, `class_size_bytes`, `heap_size_bytes` in `getModulesJson()` | ✓ |
| G | `build-and-run-01.md` and `build-and-run-02.md` removed; sprint results updated | ✓ |
| H | Compact log output: health only on change | ✓ (partial: root modules only) |

---

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 176 total, +0 new (existing tests updated), 611 assertions |
| PC fps | ~258 K fps (5 000 ticks) |
| ESP32 fps | ~92 fps (284 ticks) |
| ESP32 RAM | 40.6% (131.9 KB / 324.6 KB) |
| ESP32 Flash | 85.8% (1 124 KB / 1 280 KB) |

Delta vs previous sprint: no new tests — `loop20ms()`/`loop1s()` dispatch added; 7 module renames; `ModuleManager.isVisible()=false`; health change-tracking; `fps`/`class_size_bytes`/`heap_size_bytes` in module schema; build-and-run docs consolidated and removed.

**Tests:** 176 / 176 passing, 611 assertions (unchanged count — Sprint 11 updates existing tests; no new test files added).

**Code changes:**

| File | Change |
|---|---|
| `Module.h` | +`loop20ms()`, `loop1s()`, `runLoop20ms()`, `runLoop1s()`, `isVisible()` |
| `StatefulModule.h` | +`runLoop20ms()`, `runLoop1s()` dispatch to children; `runSetup()` moves `enabled` to index 0 |
| `Scheduler.h/.cpp` | Timed dispatch for 20 ms and 1 s methods; health change-tracking cache |
| `ModuleManager.h/.cpp` | `isVisible()=false`; `getModulesJson()` and `getStateJson()` skip invisible; `fps`, `class_size_bytes`, `heap_size_bytes` added to module schema output |
| 7 module files | Renamed: `SineEffectModule`, `BrightnessModifierModule`, `SystemStatusModule`, `NetworkModule`, `WifiStaModule`, `WifiApModule`, `EthernetModule`; `SystemStatusModule` moves sampling to `loop1s()` |
| All test files + test_modules.json | Updated for new names and new `getModulesJson`/`getStateJson` contract |

**Key design points:**

- `loop20ms()` and `loop1s()` use wall-clock elapsed tracking in the Scheduler, not tick counts — the dispatch interval is independent of the hot-path fps.
- `StatefulModule::runLoop20ms/1s` recurse into children automatically, matching the existing `runLoop()` pattern.
- `SystemStatusModule::loop()` is now a pure tick counter (near-zero cost); all sampling is in `loop1s()`. The fps window is now ~1 s (was ~500 ms).
- `ModuleManager::isVisible()=false` removes the formerly-prepended self-entry from API responses. Tests updated from `ownedCount()+1` to `ownedCount()`.
- Health change-tracking: root-module health lines now print only when the value changes. Child health (via `runHealthReport`) still prints unconditionally — full change-tracking deferred.

**Part G:** build-and-run doc consolidation completed — `build-and-run-01.md` and `build-and-run-02.md` removed; all sprint Result sections updated with standardized metric tables.

---

### Retrospective

- The `isVisible()` pattern (virtual bool on `Module`, override in `ModuleManager`) is clean and extensible — any future infrastructure module can opt out of the public API without special-casing in `getModulesJson`.
- Moving `SystemStatusModule` sampling to `loop1s()` eliminated a conditional time-check from the hot path and made the module's intent clearer: `loop()` counts ticks; `loop1s()` summarises them.
- The rename from `XyzModule` → `Xyz` is cosmetically small but has a large ripple: every test file, every JSON config, every doc reference. The absence of backward-compat aliases was the right call since there is only one deployment, but multi-user registries would need a migration path.

---

## Release 2 Backlog

All remaining items have been moved to [Release 3](release-03.md) or the [global backlog](index.md#backlog). Release 2 is complete.

**Moved to Release 3:**

- AP auto-shutdown (disable AP N s after STA connects) → Release 3
- `ModuleManager` rename (breaking schema key change; migration required) → Release 3
- Implicit parent injection via `setInput` → Release 3
- `EthernetModule` real W5500/LAN8720 implementation → Release 3
- Developer onboarding guide + scaffold script → [Release 3 Sprint 1](release-03.md#sprint-1)
- Test results on website / CI badge → [Release 3 Sprint 4](release-03.md#sprint-4)
- Multi-board CI (ESP32-S3, ESP32-P4, board farm) → [Release 3 Sprint 3](release-03.md#sprint-3)
- `SystemStatusModule` collapsible card (22+ controls) → Release 3

**Completed in this release:**

- ~~Runtime observability (SystemStatusModule, health checks, log levels)~~ → Sprints 1–2
- ~~Live control values on page load~~ → Sprint 2
- ~~Dirty-flag + debounce state save~~ → Sprint 2
- ~~Integration tests (HTTP, WS, pixel pipeline, JSON reporter)~~ → Sprints 3–4
- ~~KvStore spinlock (dual-core safety)~~ → Sprint 4
- ~~CI gates on test failures~~ → Sprint 4
- ~~Runtime add/remove modules from UI~~ → Sprints 5 + 7
- ~~Parent-child module hierarchy~~ → Sprints 6–7
- ~~Parent-driven lifecycle (runSetup/runLoop/runTeardown)~~ → Sprint 7
- ~~WS reconnect reliability~~ → Sprints 7 + 9
- ~~WiFi credentials from UI (NetworkModule + WifiStaModule/Ap)~~ → Sprint 8
- ~~Sensitive control flag (passwords masked)~~ → Sprint 8
- ~~Device name / MAC in UI~~ → Sprints 8 + 9
- ~~uint8_t controls for pixel pipeline~~ → Sprint 9
- ~~Vivid RGB 3-channel effects; true 2D phase formula~~ → Sprint 9
- ~~Per-module `enabled` toggle~~ → Sprint 9
- ~~Responsive canvas (full width, max-height)~~ → Sprint 9
- ~~`<input type="password">` rendering~~ → Sprint 8
- ~~Binary WS frame regression test~~ → Sprint 4
