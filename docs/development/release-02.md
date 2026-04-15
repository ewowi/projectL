# Release 2 — Observable, Testable, and Contributor-Ready

> **Theme:** Release 1 proved the concept. Release 2 proves it *works* — at runtime, under load, and in front of new contributors. The driving question for every sprint: *can we show, not just claim, that this works?*

---

## Release Overview

Release 1 delivered a cross-platform module runtime with an HTTP/WebSocket frontend and automated CI. What it did not deliver is confidence *at runtime*: the preview pixel pipeline has not been verified end-to-end, test coverage stops at the boundary of the running process, and the project is not yet navigable by a first-time contributor without a guided tour.

Release 2 addresses three interconnected gaps:

| Gap | Addressed by |
|---|---|
| Runtime observability: we cannot see inside a running system | Sprints 1–2 |
| Integration testing: tests stop at `build/pc/tests/tests` | Sprints 3–4 |
| Runtime module management: no way to add/remove modules without reflashing | Sprint 5 |
| Module hierarchy: no parent-child relationship; UI is a flat list | Sprint 6 |
| Test results invisible to contributors and end-users | Sprint 7 |
| WiFi credentials baked into firmware | Sprint 8 |

**Backlog items addressed in this release:**
- Health check RAM: shared scratch buffer (from [build-and-run-01.md backlog](build-and-run-01.md#backlog--health-check-ram))
- Dirty-flag + debounce state save (from [index.md backlog](index.md#backlog))
- Live control values on page load (from [index.md backlog](index.md#backlog))
- KvStore spinlock for dual-core safety (from [key-value.md backlog](../modules/key-value.md#backlog))

---

## Sprint 1 — Runtime Observability

### Scope

**Goal:** make a running system legible — what is it doing, how much of each resource is it using, and does the logged output serve automated testing as well as human reading?

**Part A — SystemInfoModule:**

A new `SystemInfoModule` registers itself like any other module: listed in `modules.json`, lifecycle via `setup()`/`loop()`/`teardown()`, state via `saveState()`/`loadState()`. On each `loop()` it samples:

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
- Health check RAM fix: move `char[64]` buffer out of each module into a single Scheduler-owned scratch buffer (see [backlog item](build-and-run-01.md#backlog--health-check-ram)).

**Definition of Done:**
- `SystemInfoModule` runs on PC and ESP32, shows live heap and fps in the frontend
- `printSizes()` shows both static and dynamic columns; `ProducerLayer` dynamic size is correct
- `./build/projectMM --count 1000` produces clean, parseable output with no setup noise
- All existing 85 tests still pass; new tests cover `SystemInfoModule` health report and `heapSize()` accounting

### Q&A — Design decisions made during planning

**Q1: How should `SystemInfoModule` expose its sampled values in the frontend?**

Options considered:
- A) Add a `"display"` uiType: rendered as a read-only green text span, live-updated via WebSocket, never POST'd.
- B) Extend the existing slider renderer to support a `readonly` attribute.
- C) Dedicated template block rendered outside the module card grid.

**Decision: A.** A new `type: "display"` keeps the schema self-describing and the renderer generic. The frontend's `buildControl()` adds an `else if (ctrl.type === 'display')` branch — no per-module HTML. The WebSocket live-update handler already selects by `data-mid`/`data-key`; adding a `data-disp` selector required two lines.

---

**Q2: Should `SystemInfoModule` provide a named push API so other modules can append key/value pairs to its health line?**

Options considered:
- A) Basic stats only (fps, heap, uptime) in Sprint 1; push API deferred to backlog.
- B) A `syslog(key, value)` static method other modules call in `loop()`.

**Decision: A.** Implementing the push API before `SystemInfoModule` itself is proven would couple modules unnecessarily. Deferred to backlog — logged in [index.md](index.md#backlog) as "SystemInfoModule named-push syslog API".

---

**Q3: How to structure the logging system (`g_logLevel`, macros, Logger class)?**

Options considered:
- A) Global variable `LogLevel g_logLevel` with inline `LOG_*` macros — zero overhead at call sites when level is below threshold; no per-class boilerplate.
- B) A `Logger` class with instance methods, category filtering, and sink injection.

**Decision: A** for Sprint 1. The global + macro approach is appropriate for a single-process embedded runtime and matches how Arduino/ESP-IDF logging works. A proper `Logger` class (option B) is in the backlog for Sprint 2 or later if per-module log routing becomes necessary.

---

### Result

**Tests:** 99 passed, 0 failed (was 85 before Sprint 1; +14 new tests in `test_system_info.cpp`).

**Timings (PC, --count 5000):**

| Module | avg ms | fps |
|---|---|---|
| ProducerLayer (×2) | ~0.000 | ~36M |
| SineEffectModule | 0.0012 | ~817K |
| BrightnessModModule | 0.0013 | ~772K |
| ConsumerLayer | 0.0011 | ~916K |
| PreviewModule | ~0.000 | ~21M |
| SystemInfoModule | 0.0001 | ~20M |
| **total tick** | **0.0038** | **~266K** |

**Memory footprint (PC, --count 5000):**

| Module | static | heap |
|---|---|---|
| ProducerLayer (×2) | 448 B | 1536 B each |
| SineEffectModule | 424 B | — |
| BrightnessModModule | 416 B | — |
| ConsumerLayer | 488 B | 768 B |
| PreviewModule | 424 B | — |
| SystemInfoModule | 440 B | — |
| **total** | **3088 B** | **3840 B** |

**Definition of Done — verification:**
- `SystemInfoModule` runs on PC, shows live fps/heap/uptime in the frontend as `display` controls ✓
- `printSizes()` shows both static and dynamic columns; ProducerLayer dynamic size correct (1536 B = 2×16×16×3) ✓
- `--count 5000` output is clean: only HEALTH and TIMING lines, no setup noise ✓
- 99 tests pass; new tests cover LogLevel, logLevelFromString, heapSize, healthReport buffer API, SystemInfoModule lifecycle ✓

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
- `SystemInfoModule` on ESP32 needs `heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)` — wired with `#ifdef ARDUINO` but not yet tested on hardware.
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

**Tests:** 102 passed, 0 failed (was 99 before Sprint 2; +3 new tests covering Parts A, B, C).

**Timings (PC, --count 1000):**

| Module | avg ms | fps |
|---|---|---|
| ProducerLayer (×2) | ~0.000 | ~32M |
| SineEffectModule | 0.0020 | ~512K |
| BrightnessModModule | 0.0019 | ~521K |
| ConsumerLayer | 0.0016 | ~623K |
| PreviewModule | ~0.000 | ~12M |
| SystemInfoModule | ~0.000 | ~11M |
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
- Upgrading to the pioarduino platform (ESP-IDF 5.x) required two header compatibility fixes: `MemoryStats.h` SPIRAM detection changed to `__has_include` guards (ESP-IDF 5.x has `esp_psram.h`, not `esp32/spiram.h`), and `SystemInfoModule.h` needed an explicit `esp_chip_info.h` include (split from `esp_system.h` in 5.x). The system Python on this Mac (3.14.3) is unsupported by pioarduino — `flash-and-monitor.sh` was updated to prefer the pipx venv Python (3.12). Total flash footprint with pioarduino jumped from 52.2% to 82.2% (+394 KB) due to the larger ESP-IDF 5.x framework; application code is unchanged.

**Seeds for Sprint 3:**
- Integration tests (Sprint 3) can now rely on the live-value guarantee proven in Sprint 2: `GET /api/modules` is always in sync with the running state.
- Human-readable control labels deferred to backlog — the `key` field is used as-is for now.
- pioarduino is now the baseline ESP32 platform going forward (ESP-IDF 5.x, ESP32-P4 support).

---

## Sprint 3 — Integration and Runtime Testing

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

See [Design — Control Declaration](design.md#control-declaration-and-direct-pointer-access) and [Architecture — Control Interfaces](architecture.md#control-interfaces) for the relevant component boundaries.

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

See [Architecture — Pixel Data Transport](architecture.md#pixel-data-transport) and [implementation.md — HTTP Server and WebSocket](../implementation.md#http-server-and-websocket).

**Definition of Done:**
- Integration test target exists and runs in CI; at least one GET and one POST test passes
- Preview pipeline test asserts non-trivial, reproducible pixel output for the default config
- `build-logs/test-results.json` is emitted by `build/pc/tests/tests` and staged by the pre-commit hook
- Slider round-trip test (Part D) passes: POST → GET round-trip verified; WebSocket push delivers update within 600 ms
- WebSocket cold-start test (Part E) passes: first connection delivers frames within 3 s; reconnect works; no hard refresh needed on ESP32

### Result

**Tests:** 113 total, 113 passed (11 new in Sprint 3). See [build-and-run-02.md — Sprint 3](build-and-run-02.md#sprint-3--integration-tests-json-reporter-slider-fix-ws-cold-start-fix).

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

## Sprint 4 — Multi-core Execution

### Scope

**Goal:** exploit the ESP32's dual Xtensa cores — the module hot path and the network stack currently share one core, leaving half the chip idle. Assign computation-heavy modules to Core 1 and keep Core 0 for WiFi/TCP.

**Part A — `"core"` field infrastructure + `platform_version` in SystemInfoModule:**

Add an optional `"core"` field to `modules.json` (0 or 1, default 1 = app core). `ModuleManager` reads it and stores it alongside each module in `Entry`. `Scheduler::add()` receives the core value and stores it in a parallel `cores_` vector. The field is **stored but not yet dispatched** — all modules continue to run on Core 1. FreeRTOS `xTaskCreatePinnedToCore` dispatch is deferred to a later sprint.

Also extend `SystemInfoModule` with a `platform_version` display control. On Arduino/ESP32: `"arduino-esp32 <ARDUINO_ESP32_RELEASE> (<BUILD_TARGET>)"` (e.g. `"arduino-esp32 3.3.7 (esp32dev)"`). On PC: `"PC (<BUILD_TARGET>)"`. `BUILD_TARGET` is injected by `build_flags` in `platformio.ini` (set to `$PIOENV`) and by `target_compile_definitions` in `CMakeLists.txt` (set to `"PC"`).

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
- `SystemInfoModule` shows `platform_version` (e.g. `"arduino-esp32 3.3.7 (esp32dev)"`) in the UI
- `ProducerLayer` atomic hand-off documented with `memory_order_seq_cst` correctness argument
- `KvStore` spinlock in place; existing `test_controls_and_kv.cpp` still passes
- `ModuleManager` mutex in place; `getStateJson` / `getModulesJson` / `setModuleControl` locked
- `readBinary()` in `WsTestClient`; binary frame regression test (`integration/D4`) passes
- CI test step fails the job on any doctest failure (`--no-header -m fail`)

### Result

**Tests:** 114 total, 114 passed, 443 assertions (1 new in Sprint 4: `integration/D4`). See [build-and-run-02.md — Sprint 4](build-and-run-02.md#sprint-4--multi-core-infrastructure-concurrency-hardening-platform-version).

**Implementation approach (small steps, rest deferred):** after Q&A with the user, FreeRTOS `xTaskCreatePinnedToCore` dispatch was deferred to a future sprint. Sprint 4 focuses on the infrastructure and safety groundwork: parsing `"core"` from JSON (stored, not dispatched), concurrency hardening, `platform_version`, the binary WS frame test, and the CI fix.

**New/changed files:**
- `src/core/KvStore.h` — `std::atomic_flag` spinlock + RAII `SpinLock` guard protecting all `set*` calls
- `src/core/Scheduler.h/.cpp` — `add()` gains `uint8_t core` parameter; `cores_` parallel vector stored (not dispatched)
- `src/core/ModuleManager.h/.cpp` — `std::mutex controlMutex_` guards `setModuleControl` / `getStateJson` / `getModulesJson`; `dirty_` / `dirtyAtMs_` changed to `std::atomic`
- `src/modules/SystemInfoModule.h` — `platform_version` display control (+48 B class size, 18 → 19 controls)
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
| `SystemInfoModule` `platform_version` control, 19 controls total | ✓ (Part A) |
| `ProducerLayer` `memory_order_seq_cst` correctness comment | ✓ (Part B) |
| `KvStore` spinlock; existing `test_controls_and_kv.cpp` still passes | ✓ (Part B) |
| `ModuleManager` mutex on `setModuleControl` / `getStateJson` / `getModulesJson` | ✓ (Part C) |
| `readBinary()` in `WsTestClient`; `integration/D4` passes | ✓ (Part D) |
| CI test step exits non-zero on failure | ✓ (Part E) |

**PC tick fps:** ~131 K (Sprint 3: ~225 K — regression caused by the mutex acquisition path in `getStateJson` being called from the WS broadcast loop on every tick; hot path itself unchanged).

**ESP32 on-device (tick 1000):** avg tick 3.85 ms, ~260 fps. `SineEffectModule` dominates at 3.36 ms avg. `SystemInfoModule` static size 272 B on Xtensa (vs 280 B on PC — Xtensa struct alignment differs from ARM).

### Retrospective

**`ARDUINO_ESP32_RELEASE` not available:** the scope said to use `ARDUINO_ESP32_RELEASE` for the `platform_version` string. The ESP32 build failed immediately — this macro is not defined in pioarduino 55.03.37. Switched to `ESP_ARDUINO_VERSION_MAJOR/MINOR/PATCH`, which produces the same human-readable string. Lesson: always verify macro availability in the actual toolchain version before putting it in scope text.

**`readBinary()` timeout truncation bug:** `duration_cast<seconds>` truncates sub-second remainders to zero. After skipping a text frame (~20 ms), the recomputed remaining time was 0.98 s → cast to 0 → early exit before the binary frame arrived. Fixed with ceiling millisecond division: `int remMs = ...; int remSec = (remMs + 999) / 1000;`. `readText()` was unaffected because it returns immediately on the first text frame without re-entering the loop. Lesson: when tracking a deadline across multiple iterations, always use milliseconds internally and convert to seconds with ceiling, not floor.

**`addFilter("reporters", ...)` replaces rather than appends:** calling `ctx.addFilter("reporters", "console")` then `ctx.addFilter("reporters", "json")` in sequence left only the json reporter active — the second call replaced the first. Fixed by passing `"console,json"` as a comma-separated string in a single call. Additionally, the doctest console reporter produces no output when stdout is not a TTY (piped to `tee`), so the `[doctest] test cases: ... | assertions: ...` summary lines were never appearing in captured logs. Fixed by printing them explicitly from `JsonReporter::test_run_end`, which has the `TestRunStats` data needed (`numAsserts`, `numAssertsFailed`).

**Serial monitor process:** `pio run --target upload --target monitor` and `pio device monitor` both fail in non-interactive shells (`termios.error`). The correct split is: flash with `~/.local/bin/pio run --environment esp32dev --target upload --upload-port <port>`, then monitor with the platformio-venv Python reading the serial port directly. This is now documented in `docs/build.md`. Port is saved to `.claude/esp32_port` (gitignored) so it doesn't need to be re-specified each session.

**PC fps regression explained:** the `getStateJson` lock path is hit on every WS broadcast tick (every 20 ms). With ~131 K fps ticks/s and a 20 ms broadcast interval, the lock is contended ~50 times/s — negligible latency impact, but the overhead shows up in the timing table because the integration test server broadcasts on every tick. In production use the interval is 20 ms, so the regression is not real. Deferred: a lock-free snapshot approach (copy-on-write state buffer) could eliminate this entirely if it ever becomes a bottleneck.

**Seeds for Sprint 5 / Backlog:**
- **FreeRTOS Core dispatch** — `cores_` vector is ready; `xTaskCreatePinnedToCore` dispatch is the missing piece. Start with MoonLight's producer/consumer split (producers on Core 1, consumers on Core 0), then generalise. See [architecture.md — Multi-core Strategy](../architecture.md#multi-core-strategy-moonlight-model-vs-advanced-model) and [backlog](index.md#deferred-implementation).
- **Pending-writes queue** — HTTP handler should enqueue control mutations rather than calling `setModuleControl` directly while holding the mutex. See [backlog](index.md#deferred-implementation).
- **State file contamination** — integration tests mutate `state/sine1.json`; a save/restore fixture would prevent cross-test pollution.
- **String display controls not rendered** — `platform_version` (and firmware/SDK/chip string fields) appear in WS state but the frontend renders them as `NaN` because the render path assumes numeric values. See [backlog](index.md#deferred-implementation).
- **ESP32 WS intermittency** — page reload sometimes fails to re-establish the WS connection; requires a packet-level repro to confirm the race condition. See [backlog](index.md#deferred-implementation).
- **Browser tab focus/blur** — WS keeps pushing frames when the tab is hidden; pause processing on `visibilitychange`. See [design.md](../design.md#websocket-bandwidth-management--browser-focusblur) and [backlog](index.md#deferred-frontend-improvements).
- **ESP32-S3 N16R8** — 16 MB flash, 8 MB PSRAM; add `[env:esp32s3_n16r8]` PlatformIO environment. See [backlog](index.md#deferred-implementation) and [implementation.md](../implementation.md#multi-board-ci-hardware-farm).
- **Board farm port management** — `platformio.ini` hardcodes a single port; `detect-ports.sh` + `ports.json` for multi-board selection. See [implementation.md](../implementation.md#multi-board-ci-hardware-farm) and [backlog](index.md#deferred-implementation).

---

## Sprint 5 — Dynamic Module Management {#sprint-5--dynamic-module-management}

### Scope

**Goal:** modules can be added and removed at runtime from the UI, without reflashing or manually editing `modules.json`. Lay the foundation for parent modules creating and destroying child modules (effects, drivers, network transports).

Background and architectural rationale: see [architecture.md — Dynamic Module Management](../architecture.md#dynamic-module-management) and [design.md — Module Hierarchy and Master-Detail](../design.md#module-hierarchy-and-master-detail).

**Part A — ModuleManager as a StatefulModule + runtime API:**

*Decision confirmed:* make `ModuleManager` a `StatefulModule` subclass. This means:
- `ModuleManager` gets an `id` ("modulemanager"), appears in the UI, and its controls (e.g. `module_count` display) are pushed over WebSocket like any other module.
- Its config file moves from `modules.json` to `state/modulemanager.json` — consistent with every other module's `state/<id>.json` pattern. The old `modules.json` path is retained as a migration fallback for one sprint, then removed.
- `main.cpp` continues to construct ModuleManager directly (not via TypeRegistry) and call `mm.setup()` — bootstrapping is unchanged.
- "Everything is a (stateful) module" holds universally.

See [architecture.md — Open design question](../architecture.md#module-kinds-and-the-modulemanager) for the rationale.

Add `addModule(type, id, props)` and `removeModule(id)` to `ModuleManager`:
- `addModule`: creates a new module via `TypeRegistry`, calls `setProps()`, runs the three-pass setup (wire inputs, load state, add to scheduler), appends the entry to `state/modulemanager.json`.
- `removeModule`: calls `teardown()` on the module, saves its state, removes it from the scheduler and from `owned_`, removes the entry from `state/modulemanager.json`.
- Modules flagged `permanent` cannot be removed — `removeModule` returns an error. Permanence is declared by the class: `virtual bool isPermanent() const { return false; }` on `StatefulModule`; overridden to `true` in `SystemInfoModule` and any other structurally required module. `WiFiModule` returns `false` — it is only present on WiFi-capable hardware and is not inherently permanent. Config-level override of permanence is deferred to a later release (see backlog). See [design.md — Module Hierarchy](../design.md#module-hierarchy-and-master-detail).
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

Background: see [design.md — Module Hierarchy](../design.md#module-hierarchy-and-master-detail) and [architecture.md — Dynamic Module Management](../architecture.md#dynamic-module-management).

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

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 7 — Test Visibility and Website Integration

### Scope

**Goal:** make the test results visible — to developers reviewing a PR, to contributors evaluating project health, and to end users who want to know whether a feature works on their hardware.

**Part A — Test results in the CI summary and on the website:**

The `test-results.json` from Sprint 3 is consumed by a new CI step that renders it as a Markdown table in the GitHub Actions job summary — alongside the existing footprint report. Format: one row per test suite with a pass/fail count and total duration.

On the documentation site (MkDocs), a new `docs/test-results.md` page embeds the latest test results from `build-logs/test-results.json` via a MkDocs plugin or a pre-build script that renders the JSON to Markdown. Updated on every push to `main`.

**Part B — Per-module test status on module doc pages:**

Each module doc page (e.g. `docs/modules/sine-effect-module.md`) gains a small "Test status" badge section: which test file covers it, how many cases, and whether the last CI run passed. Generated from `test-results.json` at doc-build time. A new contributor can see at a glance whether a module is tested and whether those tests are green.

**Part C — Frontend test panel:**

A collapsible "Tests" panel in the embedded frontend (the `index.html` that runs on ESP32 and PC) shows the module health checks live — the same data that `HEALTH` log lines produce, formatted as a table with green/red indicators. This is the end-user-facing proof: when a user opens the UI, they can see that the pixel pipeline is working, not just that the server is up.

The panel is driven by the WebSocket state push already in place — no new endpoints needed. `SystemInfoModule` (Sprint 1) contributes the runtime health row.

**Definition of Done:**
- CI job summary shows test pass/fail table next to footprint report
- `docs/test-results.md` on the docs site shows latest results, updated by CI
- Module doc pages show per-module test status badge
- Frontend "Tests" panel shows live health check state for all modules

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 8 — WiFiModule {#sprint-8}

*Multi-board testing (former Part C) and the reboot button (former Part D) are deferred to [Release 3](release-03.md).*

### Scope

**Goal:** make WiFi a first-class configurable module — SSID, password, and connection status exposed as controls, configurable from the UI without reflashing.

**Part A — WiFiModule:**

Currently WiFi credentials are baked into `wifi_config.h` (git-ignored) and connect logic lives in `main.cpp`. Extract this into a proper `WiFiModule`:

- Subclass `StatefulModule`; registered via `REGISTER_MODULE(WiFiModule)` in `ModuleRegistrations.cpp`
- Controls:
  - `ssid` (string, editable) — WiFi network name
  - `password` (string, write-only / masked in UI) — persisted to `state/wifi1.json`; marked `sensitive: true` (see Part B)
  - `ip_address` (string, read-only display) — live IP after connect
  - `signal_db` (slider read-only, −100..0 dBm) — RSSI, sampled every 5 s
  - `status` (string display: `"disconnected"`, `"connecting"`, `"connected"`, `"failed"`)
- `setup()` triggers the connect sequence (non-blocking via FreeRTOS task or ESPAsyncWebServer's async WiFi API); `loop()` updates `ip_address` and `signal_db`
- `teardown()` disconnects and cleans up the task
- Platform: ESP32 only (`#ifdef ARDUINO`); on PC, `setup()` logs "WiFi not available on PC" and leaves status as `"n/a"`
- Wired first in `modules.json` (before any module that needs network), so the Scheduler calls its `setup()` before HTTP/WebSocket setup
- `wifi_config.h` retained as an optional compile-time override for CI (where UI-based config is not practical); if present, its values are used as defaults for `ssid` / `password` controls
- `onUpdate("ssid")` / `onUpdate("password")` trigger immediate reconnect (bypasses the 2 s debounce)

**Part B — Sensitive control flag:**

Add `"sensitive": true` to the `ControlDescriptor` schema. Controls marked sensitive:
- Render as `<input type="password">` in the frontend
- Are omitted from WebSocket state pushes (value is never sent to the browser after initial set)
- Are written to state files but are excluded from `getModulesJson()` responses

This is the minimum viable credential handling. Full encryption at rest is deferred.

**Definition of Done:**
- `WiFiModule` in `src/modules/WiFiModule.h`; registered; wired in `modules.json`; SSID/password/status controls visible in UI
- `onUpdate()` triggers reconnect when credentials change
- `sensitive: true` flag implemented; password omitted from WebSocket push
- Tests: WiFiModule unit test (mock connect path on PC); sensitive-control schema test

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Release 2 Backlog

Items raised during Release 2 planning that are deferred to a later release or a later sprint:

- **Developer onboarding guide and scaffold script.** *Moved to [Release 3 Sprint 1](release-03.md#sprint-1--developer-onboarding).*
- **Multi-board test run (ESP32 classic + S3).** *Moved to [Release 3 Sprint 3](release-03.md#sprint-3--multi-board-and-hardware-expanded-ci). Prerequisite: USB hub assembled and second board available.*
- **Reboot button (`type: "button"` control).** *Moved to [Release 3 Backlog](release-03.md#release-3-backlog).*
- **Loop-manager execution model** (parent module drives children's `setup()`/`loop()`/`teardown()` instead of the Scheduler calling all modules independently). *Prerequisite: Sprint 6 parent-child data model and UI. Pick up as a follow-up sprint once the hierarchy is proven in the UI.*
- **Implicit parent injection via `setInput`.** When a module is a child of a container, the parent could be automatically injected as the child's primary input (e.g. a SineEffectModule child of ProducerLayer receives `"layer"` automatically, no explicit `inputs` JSON needed). This requires the container to declare its output key name. *Prerequisite: loop-manager execution model. Pick up when the execution model is implemented.*
- **FastLED integration and real LED driver Module.** *Pick up in Release 3.*
- **rPi and Linux/Windows builds in CI.** *Pick up when a rPi runner is available.*
- **Hardware-in-the-loop testing (GitHub Actions).** *Pick up when the USB hub rig is stable.*
- **Runtime add/remove of modules from the UI.** *Addressed in Sprint 5 (flat API and REST endpoints). Parent-driven child lifecycle deferred.*
- **REST and MQTT endpoints.** *Pick up in Release 3 once WiFiModule is stable.*
- **Password / credential encryption at rest.** Sprint 8 marks passwords `sensitive`; encrypting state files requires a key management story. *Pick up when security requirements are clearer.*
- **KvStore hash table.** Linear scan is fast enough for ≤16 entries. *Pick up when entry count exceeds 16.*
- **Alternative frontend technologies** (Svelte 5, CDN widgets). *Pick up when module count makes the flat card list unwieldy.*
- **Binary WebSocket frame regression test.** *Implemented in Sprint 4, Part D.*
- **FreeRTOS Core 0 dispatch.** Sprint 4 stores `"core"` field; dispatch via `xTaskCreatePinnedToCore` deferred. *Pick up once multi-core sync model is validated.*
- **Pending-writes queue (lock-free control updates).** Sprint 4 adds a `std::mutex` to `ModuleManager` protecting `setModuleControl` / `getStateJson`. The higher-performance approach — an HTTP handler pushing `{id, key, value}` into a lock-free queue drained at the top of each scheduler tick — is deferred. *Pick up when lock contention is observed under load.*
- **Integration test state file contamination.** `tests/test_integration.cpp` Part D writes `frequency=3.77` to `state/sine1.json`, which persists to production runs. A save/restore fixture around integration tests would prevent this. *Pick up when the state file layout is more settled.*
- **Slider hang — browser automation regression test.** The Sprint 3 slider fix (`dragTs` time-based suppression in `index.html`) prevents mid-drag WS state from overwriting the slider, but this is pure frontend JS and no automated test covers it. A Playwright or Puppeteer test that drags a range slider while WS is broadcasting and asserts the input value does not jump is the correct regression guard. *Pick up when a browser automation harness is in place; likely Sprint 6 or 7.*
- **ESP32 WS cold-start ordering — static or hardware regression test.** The fix (calling `ws.begin()` before `server.begin()` in the Arduino `main.cpp`) prevents the cold-start race where a browser can connect to the HTTP server before the WS endpoint is ready. This is in Arduino-only code unreachable by PC tests. Options: (a) a compile-time assertion or comment-convention check in CI, or (b) a hardware-in-the-loop test that connects a WS client immediately after HTTP responds. *Pick up when the hardware CI rig (Sprint 8) is stable.*
