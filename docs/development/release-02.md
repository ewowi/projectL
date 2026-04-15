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
| Contributor readiness: onboarding requires tribal knowledge | Sprints 5–6 |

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

Extend doctest's reporter to emit a JSON summary (`build-logs/test-results.json`) alongside the human-readable log. Format: array of `{suite, name, passed, duration_ms}`. This JSON becomes the source of truth for the test dashboard in Sprint 6.

**Definition of Done:**
- Integration test target exists and runs in CI; at least one GET and one POST test passes
- Preview pipeline test asserts non-trivial, reproducible pixel output for the default config
- `build-logs/test-results.json` is emitted by `build/pc/tests/tests` and staged by the pre-commit hook

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 4 — Multi-core Execution

### Scope

**Goal:** exploit the ESP32's dual Xtensa cores — the module hot path and the network stack currently share one core, leaving half the chip idle. Assign computation-heavy modules to Core 1 and keep Core 0 for WiFi/TCP.

**Part A — Core and task affinity per module:**

Add an optional `"core"` field to `modules.json` (0 or 1, default 1 = app core). `ModuleManager` passes this to the Scheduler. The Scheduler's `loop()` dispatches modules with `core == 1` on the Arduino `loop()` task (Core 1) and modules with `core == 0` on a pinned FreeRTOS task.

Start conservatively: `ProducerLayer` + effects on Core 1, `ConsumerLayer` + `PreviewModule` on Core 1 too (no split yet). The goal is the infrastructure, not immediately parallelising the pixel pipeline.

**Part B — Double-buffer concurrency hardening:**

`ProducerLayer`'s atomic index swap is currently correct for single-producer/single-consumer on one core. With multi-core dispatch, the producer and consumer may run on different cores simultaneously. Verify the atomic hand-off is sequentially consistent on Xtensa SMP (it is — `std::atomic` with `memory_order_seq_cst` is correct); add a comment to `ProducerLayer.h` documenting the guarantee.

KvStore: add the spinlock deferred from [key-value.md backlog](../modules/key-value.md#backlog) — a single `std::atomic_flag` spinlock protecting `set*` operations. `get*` remains unsynchronised (safe for single-reader hot path).

**Part C — Multi-core performance measurement:**

After Part A is in place, measure the ESP32 tick rate with and without core pinning, with and without WiFi active. Record in `build-logs/run-esp32.log` and update `build-and-run-01.md` with the new numbers.

**Definition of Done:**
- `"core"` field respected on ESP32; confirmed via `SystemInfoModule` showing per-core load
- `ProducerLayer` atomic hand-off documented with correctness argument
- KvStore spinlock in place and tested
- Tick rate measurement with core pinning recorded

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 5 — Developer Onboarding

### Scope

**Goal:** a developer who has never seen this codebase should be able to add a working Module — with tests, docs, and a JSON entry — by following a single guide, without asking questions.

**Part A — "How to add a Module" guide:**

A new `docs/guides/add-a-module.md` walks through every step with a concrete worked example (`TemperatureModule` — a simple module that reads a float from KvStore and exposes it as a control):

1. Create the class (header + source) in `src/modules/`
2. Subclass `StatefulModule`, implement the four lifecycle methods
3. Declare controls with `addControl()`
4. Override `setInput()` if wiring is needed
5. Register with `REGISTER_MODULE()` in `ModuleRegistrations.cpp`
6. Wire in `data/modules.json`
7. Write a test in `tests/test_<name>.cpp`, add to `tests/CMakeLists.txt`
8. Add a doc page in `docs/modules/<name>.md`

Each step shows the actual code. The guide ends with "run `cmake --build build/pc && build/pc/tests/tests` — all tests should pass."

**Part B — Module scaffold script:**

`scripts/new-module.py <ModuleName>` generates the boilerplate: header, source, registration stub, test file skeleton, doc page skeleton, and a `modules.json` snippet. Reduces time-to-first-compile for a new module from ~30 minutes to ~5 minutes. The generated files are intentionally sparse — enough to compile and register, not enough to hide design decisions.

**Part C — Development process documentation:**

A new `docs/guides/development-process.md` describes how projectMM is developed — not just the mechanics (sprints, backlog, CI) but the *why*: why AI-collaborative development, how to work with an AI coding assistant on a non-trivial codebase, how to write prompts that produce useful PRs, and how the Q&S (question-and-solution) cycle works. Written so a new human contributor can participate in the same workflow without feeling like they are interrupting something already in progress.

Covers:
- Sprint lifecycle (how a sprint is proposed, agreed, implemented, and closed)
- Backlog hygiene (how to raise a backlog item, how to pick one up)
- Definition of done (what makes a PR mergeable)
- AI workflow rules (from `standards-and-guidelines.md`) in plain language

**Definition of Done:**
- `docs/guides/add-a-module.md` tested: a fresh contributor (or an AI with no prior context) follows it and produces a compiling, tested module
- `scripts/new-module.py` generates all files; generated code compiles and tests run
- `docs/guides/development-process.md` published and linked from the home page and `CONTRIBUTING.md`

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 6 — Test Visibility and Website Integration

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

## Release 2 Backlog

Items raised during Release 2 planning that are deferred to a later release:

- **FastLED integration and real LED driver Module.** The runtime is now stable enough; this is the first real-world use case. *Pick up in Release 3.*
- **rPi and Linux/Windows builds in CI.** PC (macOS) CI is in place; rPi is the next target platform. *Pick up when a rPi runner is available.*
- **Hardware-in-the-loop testing.** Integration tests in Sprint 3 run on a simulated process; real device testing requires a CI runner with an attached ESP32. *Pick up when a self-hosted runner with hardware is in place.*
- **Runtime add/remove of modules from the UI.** Sprint 2 improves the control layer; full hot-reload is a larger change. *Pick up after the multi-core work in Sprint 4 is stable.*
- **KvStore hash table.** Linear scan over ≤ 16 entries is fast enough for now. *Pick up when entry count exceeds 16 in practice.*
- **Alternative frontend technologies** (Svelte 5, CDN widgets). The plain HTML frontend will scale to ~20 modules before becoming unwieldy. *Pick up when module count makes the flat list a usability problem.*
