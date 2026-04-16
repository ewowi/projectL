# Release 3 — Contributor-Ready and Hardware-Expanded

> **Theme:** Release 2 proved the system *works* at runtime. Release 3 makes it *accessible* — to new contributors who want to add a module, to users who want to configure WiFi from the UI without reflashing, to the wider ESP32 hardware ecosystem (S3, P4, multi-board CI), and to developers who want clear per-module test visibility.

---

## Release Overview

| Gap | Addressed by |
|---|---|
| New contributors need a guided path to add a module | Sprint 1 (Developer Onboarding) |
| WiFi credentials baked into firmware; not configurable from UI | Sprint 2 (WiFiModule — carried from Release 2) |
| Build and test only proven on one ESP32 variant | Sprint 3 (Multi-board and Hardware-Expanded CI) |
| Test results not visible in CI summary, docs site, or live UI | Sprint 4 (Test Visibility and Website Integration — carried from Release 2) |
| Memory footprint and hot-path efficiency not formally audited | Backlog (pick up alongside any `ModuleManager`-touching sprint) |

---

## Sprint 1 — Developer Onboarding {#sprint-1}

*Carried from [Release 2 Sprint 6](release-02.md#sprint-6--parent-child-module-hierarchy) — deferred to allow Release 2 to focus on module management and module hierarchy.*

### Scope

**Goal:** a developer who has never seen this codebase should be able to add a working Module — with tests, docs, and a JSON entry — by following a single guide, without asking questions.

*Note: this sprint depends on [Release 2 Sprint 5](release-02.md#sprint-5--dynamic-module-management) (Dynamic Module Management) for the `new-module.py` scaffold script's `modules.json` step — the scaffold generates a snippet to paste, but the runtime add/remove API is the preferred path for registering a new module without a restart.*

**Part A — "How to add a Module" guide:**

A new `docs/guides/add-a-module.md` walks through every step using actual code excerpts from the codebase (not a new module committed to `src/`). The guide uses `TemperatureModule` as a concrete worked example — a module that reads a float from KvStore and exposes it as a display control — but the code exists only in the guide, not as a compiled module.

Steps covered:
1. Create the header in `src/modules/` — subclass `StatefulModule`, implement `setup()` / `loop()` / `teardown()`
2. Declare controls with `addControl()`
3. Override `setInput()` if data-flow wiring is needed
4. Register with `REGISTER_MODULE()` in `ModuleRegistrations.cpp`
5. Add at runtime via `POST /api/modules` or the frontend UI (persists to `state/modulemanager.json`)
6. Write a test in `tests/test_<name>.cpp`, add to `tests/CMakeLists.txt`
7. Add a doc page in `docs/modules/<name>.md` and register in `mkdocs.yml`

Each step shows the actual code. The guide ends with: "run `cmake --build build/pc && build/pc/tests/tests` — all tests should pass."

**Part B — Module scaffold script:**

`scripts/new-module.py <ModuleName>` generates a minimal compilable stub: header with lifecycle stubs, one placeholder `addControl` call, registration entry, test file skeleton, and doc page skeleton. The script prints a `POST /api/modules` curl command the developer can run to register the module at runtime. Generated files are intentionally sparse — enough to compile and register, not enough to hide design decisions.

**Part C — Development process documentation:**

The sprint lifecycle is already documented in [`docs/development/index.md — Sprint Lifecycle`](index.md#sprint-lifecycle). A new `docs/guides/development-process.md` builds on this and describes the broader *why*: AI-collaborative development, how to write prompts that produce useful results, and the Q&A cycle. A short `CONTRIBUTING.md` at the repo root points to this guide.

Covers:
- Sprint lifecycle — links to [index.md#sprint-lifecycle](index.md#sprint-lifecycle) as the authoritative reference
- Backlog hygiene (how to raise a backlog item, how to pick one up)
- Definition of done (what makes a PR mergeable)
- AI workflow rules (from `standards-and-guidelines.md`) in plain language

**Definition of Done:**
- `docs/guides/add-a-module.md` verified: following the guide from scratch produces a compiling, tested module stub
- `scripts/new-module.py <Name>` generates all files; generated code compiles and passes a trivial setup/teardown test
- `docs/guides/development-process.md` published and linked from `docs/index.md` (added to the Documentation table) and `CONTRIBUTING.md`

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 2 — WiFiModule {#sprint-2}

*Carried from [Release 2 Sprint 8](release-02.md#sprint-8) Parts A and B — deferred to keep Release 2 focused on module management and hierarchy.*

### Scope

**Goal:** make WiFi a first-class configurable module — SSID, password, and connection status exposed as controls, configurable from the UI without reflashing.

**Part A — WiFiModule:**

Extract WiFi connect logic from `main.cpp` into a proper `WiFiModule`:

- Subclass `StatefulModule`; registered via `REGISTER_MODULE(WiFiModule)`
- Controls: `ssid` (string), `password` (sensitive, write-only), `ip_address` (display), `signal_db` (read-only slider, −100..0 dBm), `status` (display: `"disconnected"` / `"connecting"` / `"connected"` / `"failed"`)
- `setup()` triggers the connect sequence (non-blocking); `loop()` updates `ip_address` and `signal_db`; `teardown()` disconnects
- Platform: ESP32 only (`#ifdef ARDUINO`); on PC, `setup()` logs "WiFi not available on PC"
- `wifi_config.h` retained as compile-time override for CI; used as default values for `ssid` / `password`
- `onUpdate("ssid")` / `onUpdate("password")` trigger immediate reconnect (bypasses debounce)

**Part B — Sensitive control flag:**

Add `"sensitive": true` to `ControlDescriptor`:
- Frontend renders as `<input type="password">`
- Omitted from WebSocket state pushes after initial set
- Excluded from `getModulesJson()` responses

**Definition of Done:**
- `WiFiModule` registered; SSID/password/status controls visible in UI
- `onUpdate()` triggers reconnect on credential change
- `sensitive: true` implemented; password omitted from WebSocket push
- Tests: WiFiModule unit test (mock connect path on PC); sensitive-control schema test

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 3 — Multi-board and Hardware-Expanded CI {#sprint-3}

*Carried from [Release 2 Sprint 8](release-02.md#sprint-8) Part C — deferred until the USB hub rig is assembled and a second board variant is available.*

### Scope

**Goal:** exercise the full build-and-run pipeline across multiple ESP32 board variants (classic, S3) using a USB hub test rig.

*Prerequisites: USB hub assembled, at least two board variants physically available.*

**Part A — ESP32-S3 environment:**

Add `[env:esp32s3]` to `platformio.ini` (board-specific flags, partition tables). `[env:esp32p4]` deferred until silicon is stable.

**Part B — Multi-board flash scripts:**

Extend `scripts/flash-and-monitor.sh` to accept a board variant argument; add `scripts/multi-board-run.sh` that iterates a configured port list and captures per-board output.

**Part C — Build-and-run results:**

Run a full build-and-flash-and-capture cycle on both classic ESP32 and S3; record footprint and tick fps for each in `build-and-run-03.md`. Assert per-board: WiFiModule connects, `ip_address` is non-empty, tick fps within expected range for that silicon.

**Definition of Done:**
- `[env:esp32s3]` builds cleanly in CI
- Both boards flash and run; per-board footprint + timing captured in `build-and-run-03.md`

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 4 — Test Visibility and Website Integration {#sprint-4}

*Carried from [Release 2 Sprint 7](release-02.md#sprint-7) — deferred to keep Release 2 focused on module hierarchy and loop management.*

### Scope

**Goal:** make test results visible — to developers reviewing a PR, to contributors evaluating project health, and to end users who want to know whether a feature works on their hardware.

**Part A — Test results in the CI summary and on the website:**

The `test-results.json` from Release 2 Sprint 3 is consumed by a new CI step that renders it as a Markdown table in the GitHub Actions job summary — alongside the existing footprint report. Format: one row per test suite with pass/fail count and total duration.

On the documentation site (MkDocs), a new `docs/test-results.md` page embeds the latest test results from `build-logs/test-results.json` via a pre-build script that renders the JSON to Markdown. Updated on every push to `main`.

**Part B — Per-module test status on module doc pages:**

Each module doc page gains a small "Test status" section: which test file covers it, how many cases, and whether the last CI run passed. Generated from `test-results.json` at doc-build time.

**Part C — Frontend test panel:**

A collapsible "Tests" panel in `index.html` shows live module health checks — the same data the `HEALTH` log lines produce, formatted as a table with green/red indicators. Driven by the existing WebSocket state push; no new endpoints needed.

**Definition of Done:**
- CI job summary shows test pass/fail table next to footprint report
- `docs/test-results.md` on docs site shows latest results, updated by CI
- Module doc pages show per-module test status
- Frontend "Tests" panel shows live health check state for all modules

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Release 3 Backlog

- **Memory footprint and hot-path audit.** Two core requirements that must not be eroded: (1) smallest possible per-module instance size on ESP32 heap, (2) zero allocations in `loop()`. Candidates for Sprint 1 or 2: replace `std::vector<Entry>` in `ModuleManager` with a fixed-capacity array; audit `std::string` fields in `Entry` (each costs 24–32 bytes on the ESP32 heap); review grow-by-4 granularity for `controls_` / `children_` on devices with 520 KB RAM; profile any `std::function` captures in the hot path. *Seed from Release 2 Sprint 7 retrospective — pick up at the start of the sprint that next touches `ModuleManager`.*
- **ModuleManager rename.** After Release 2 Sprint 7, `ModuleManager`'s remaining role is factory + REST API. "Manager" implies lifecycle ownership which it no longer has. Rename to `ModuleFactory` or `ModuleRegistry` for clarity. Low-risk, high-clarity change. *Pick up at the start of any sprint that modifies `ModuleManager`.*
- **Implicit parent injection via `setInput`.** When a child is added with `parent_id`, and the parent declares a canonical output key (e.g. `ProducerLayer` declares `"layer"`), auto-fill `inputs` so the user does not need to specify it for standard parent-child pairs. *Deferred from Release 2 Sprint 7 stretch — pick up when user friction is confirmed.*
- **Reboot button (`type: "button"` control).** A button control fires a one-shot action (no value). Frontend `buildControl()` adds a `<button>` branch; clicking POSTs to `/api/action`. `SystemInfoModule` exposes a `reboot` button (`ESP.restart()` on ESP32, `exit(0)` on PC). *Pick up after WiFiModule is stable — reboot is most useful as part of WiFi reconfiguration.*
- **Password / credential encryption at rest.** Sprint 2 marks passwords as `sensitive`; encrypting the state file requires a key management story. *Pick up when security requirements are clearer.*
- **rPi and Linux/Windows builds in CI.** *Pick up when a rPi runner is available.*
- **Hardware-in-the-loop testing (GitHub Actions).** Local multi-board runs in Sprint 3; CI automation follows. *Pick up when the USB hub rig is stable.*
- **ESP-IDF vs Arduino framework trade-off.** Revisit when FastLED compatibility becomes a blocker.
