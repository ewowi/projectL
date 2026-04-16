# Development History

> This section records how projectMM is built: the process, the decisions, and the history of each release. Vision, principles, and system overview live in the [home page](../index.md); architecture, design, and implementation details live in their respective documents.

---

## How to Read This Section

projectMM follows an **Agile development process** adapted for AI-collaborative development. The terminology:

| Term | Meaning |
|---|---|
| **Release** | A major deliverable milestone. Each release has a theme (e.g. "Proof of Concept") and corresponds to a [GitHub Release](https://github.com/ewowi/projectMM/releases) tag when complete. |
| **Sprint** | A scope-boxed work cycle within a release. Each sprint has a goal, a definition of done, a result, and a retrospective. |
| **Backlog** | Items raised but explicitly deferred. Each entry notes *when* it should be picked up — a backlog item is not a forgotten one. |
| **Retrospective** | End-of-sprint reflection: what was learned, what questions were raised, and what seeds the next sprint. |

**For new contributors:** start with the latest release document to understand where the project is. Read the Backlog for contribution opportunities — items marked with a "pick up when" condition that is now met are good candidates.

---

## Development Process

- **Agile sprints.** Each sprint begins by reviewing the previous sprint's retrospective and closes by writing a new one. Sprints are scope-boxed (not time-boxed): a sprint ends when its definition of done is met.
- **Top-down refinement.** Ideas flow from vision to architecture to design to implementation, with each layer free to push back on the one above.
- **Version control.** GitHub is the primary host. The repository is [ewowi/projectMM](https://github.com/ewowi/projectMM) (will be moved/renamed to projectMM under MoonModules when appropriate).
- **CI/CD.** Automated build, test, and (where possible) deploy across PC, rPi, and ESP32. Every PR gets a footprint delta report.
- **Automated testing.** Unit, integration, and (future) hardware-in-the-loop. Coverage is part of the definition of done.
- **AI in the workflow.** Code generation and review are AI-assisted. We stay tool-agnostic: currently Claude Code for generation and CodeRabbit for PR review, with active experiments on others (e.g. Mistral Devstral).
- **Open to contributors.** The project welcomes pull requests from day one. The sprint structure, backlog, and documentation are designed so a new contributor (human or AI) can find meaningful work and understand why decisions were made.

---

## Sprint Lifecycle {#sprint-lifecycle}

This is the standard sequence for running a sprint — followed by the maintainer and by AI coding assistants alike. Each step has a prompt or action associated with it.

### Step 1 — Pre-sprint analysis

Before the implementation prompt, raise any observations, findings, or new requirements that have come up since the last sprint. These are analysed, documented in the relevant docs (`architecture.md`, `design.md`, `implementation.md`, backlog), and linked from the sprint section.

> *Prompt pattern:* "Before starting the next sprint, I have a few things to analyse — add them to the relevant docs and link from this sprint: [list]"

### Step 2 — Implementation prompt

Kick off the sprint with a standard prompt that includes:
- Which sprint to implement
- Check previous retrospectives and backlog for relevant deferred items
- Ask clarifying questions before starting; update the scope or architecture/design/implementation docs based on answers
- When done: ask to build and run on PC and ESP32, run the tests, capture and analyse logs, update `build-and-run-02.md`, and prove that the issues targeted by the sprint are resolved
- After build-and-run: add Result, DoD verification, and Retrospective to the sprint section
- If new modules were created: add a doc page in `docs/modules/` and register it in `mkdocs.yml`

> *Prompt pattern:* "Implement Release X Sprint Y. Check previous retrospectives and the backlog for anything relevant. Ask me any questions (provide options and propose the simplest and backlog the rest by default ) and update the scope (or architecture/design/implementation docs, with links). When implemented, ask if you can build and run for PC and ESP32 and run the tests, capture and analyse the logs, update `build-and-run-0X.md`, and prove the sprint issues are solved. Then add Result, DoD, and Retrospective."

### Step 3 — Q&A

The AI asks scoping questions; the maintainer answers. Answers narrow the scope, defer to backlog, or confirm. This keeps sprints small and reviewable. Aim to focus on small steps, so if alternitives are presented answer with: do the most simple alternative first and add the more complex items to future sprints or to the backlog.

### Step 4 — Watch the run

While the AI builds and runs, monitor progress in the git client (e.g. GitKraken): stage files as they appear to get a clearer view of what has changed. Use the diff view to verify that only the expected files are touched.

### Step 5 — Approve or redirect tool calls

When the AI requests permission for a tool call (shell command, file write, etc.):
- **Yes** — approve if the action looks correct.
- **Other** — redirect with a reason if the approach is wrong or unsafe.
- **Never approve `git commit`** — always evaluate the staged changes yourself first and do the commit manually after review.

### Step 6 — Sprint close

Before committing, verify the sprint is complete:
If complete, ask AI rdo the commit with a descriptive commit message.

> *Prompt (maintainer will ask AI!):* "Did we finish this sprint? Anything else before commit? if not please run the commit command with a descriptive message"

---

## Style

This section uses **we** throughout (not "I"). projectMM is intended as a community project from day one, and the voice should reflect that. Personal anecdotes and single-maintainer history belong in the Background section of the home page, framed as *learnings*, not as authorship.

---

## Standards and Guidelines

The dedicated [Standards and Guidelines](../standards-and-guidelines.md) document covers coding standards for C/C++ and JS, the anti-debt checklist, the human/AI readability rule, non-trivial testing, AI workflow rules, and the contribution workflow.

---

## Releases

| Release | Theme | Status | Tag |
|---|---|---|---|
| [Release 1](release-01.md) | Proof of Concept | Complete | [v1.0.0](https://github.com/ewowi/projectMM/releases/tag/v1.0.0) |
| [Release 2](release-02.md) | Observable, Testable, and Module-Managed | In Progress | — |
| [Release 3](release-03.md) | Contributor-Ready and Hardware-Expanded | Planning | — |

---

## Backlog

Items raised but deferred to a later release or sprint. Each entry notes **when** it should be picked up.

### Deferred features

- **Supersync.** Multi-instance synchronization inspired by drone swarms. Levels: passive mirror, active control, group control, shared processing with synchronized clocks. Includes discovery (mDNS / MQTT / explicit config) and clock sync scheme. See [architecture.md](../architecture.md#inter-instance-synchronization-supersync).
  *Pick up when:* a single-instance runtime is stable on all three platforms and real users start running more than one device together.
- **Installer / updater.** Easy first install and in-place upgrade across platforms. See [implementation.md](../implementation.md#installer--updater).
  *Pick up when:* the first demo runs end-to-end and we want external contributors to try it without a build toolchain.
- **REST and MQTT endpoints.** External control surface. See [architecture.md](../architecture.md#control-interfaces) and [integration table](../architecture.md#integration-with-home-automation-ecosystems).
  *Pick up when:* the first Module publishes stable JSON state; REST is the first transport, MQTT follows once Home Assistant integration is on the table.
- **Hardware-in-the-loop testing.** Automated deployment to real devices and observation of their output. See [implementation.md](../implementation.md#testing).
  *Pick up when:* PC native tests and a simulator (Wokwi or WASM) have stopped catching regressions that hardware does.
- **ESP-IDF vs Arduino framework.** Affects FastLED compatibility. See [implementation.md](../implementation.md#esp-idf-vs-arduino-framework).
  *Pick up when:* the first ESP32 build is needed for the walking skeleton — the answer gates the light driver story.
- **State pub/sub implementation.** Lightweight publish/subscribe mechanism to replace ESP32-sveltekit's StatefulService. Three candidates on the table: callback list, observer pattern, event queue (or a hybrid). See [architecture.md](../architecture.md#state-persistence).
  *Pick up when:* the first Module needs to react to state changes from a second source (UI plus REST, or UI plus another Module). Until then, direct reads are enough.
- **Domain / site hosting.** `moonmodules.org/projectMM` as an initial home, with a possible rename later.
  *Pick up when:* the project name is final and we are ready to publish the docs under MoonModules.
- **Final project name.** projectMM is a working title.
  *Pick up when:* a proof of concept runs on all three platforms — naming after something real is easier than naming a promise.
- **Repository move.** Transfer from `ewowi/projectMM` to `MoonModules/projectMM`. See [architecture.md](../architecture.md#platform-targets).
  *Pick up when:* the project name is final **and** a proof of concept runs on all platforms with CI/CD in place.
- **Health check RAM footprint.** Each module implementing `healthReport()` carries a `char[64]` buffer (~64 B / ~80 B on ESP32). The fix is to pass a shared Scheduler-owned scratch buffer instead (`void healthReport(char* buf, size_t len)`), eliminating all per-module allocations. See [Build and Runtime — Backlog](build-and-run-01.md#backlog--health-check-ram).
  *Pick up when:* module count grows past 10 and the cumulative RAM cost matters.
- ~~**`controls_[]` embedded cost grows with `MaxControls`.**~~ **Resolved in Sprint 1c.** `controls_[]` is now a heap-allocated pointer grown lazily in steps of 4 on each `addControl()` call. Modules with 0 controls (ProducerLayer, ConsumerLayer) pay nothing; modules with few controls (SineEffectModule: 2, BrightnessModModule: 1, PreviewModule: 1) allocate only what they need. `MaxControls` is gone; there is no upper bound. See [StatefulModule.h](https://github.com/ewowi/projectMM/blob/main/src/core/StatefulModule.h).
- **Graceful shutdown / forced teardown on ESP32.** `teardown()` is never called during normal Arduino operation — the device loops forever. `saveAllState()` is therefore called at the end of `setup()` to persist initial props on first boot. This covers the startup case but not runtime control changes.
  *Easy fix in place:* `mm.saveAllState()` at end of `setup()` — initial state always persisted.
  *Pick up when:* live control mutation is in place. Wire a **dirty-flag + debounce timer** (e.g. save 2 s after the last change) into the live-mutation path so flash writes are batched, not one-per-keypress.
- **WiFiModule.** WiFi connect as a `StatefulModule` with `ssid`, `password`, `ip_address`, `signal_db`, and `status` controls. Password marked `sensitive: true` (omitted from WebSocket push). `onUpdate()` triggers reconnect on credential change. Platform: ESP32 only.
  *Pick up in:* [Release 2 Sprint 8](release-02.md#sprint-8).
- **Multi-board CI test rig.** USB hub (16 ports) with classic, S3, and P4 ESP32 boards. `scripts/multi-board-run.sh` iterates the port list, flashes each variant, captures boot output, asserts health. See [implementation.md — Multi-board CI](../implementation.md#multi-board-ci).
  *Pick up when:* USB hub assembled and at least two board variants available.
- **Sensitive control flag (`sensitive: true`).** Controls marked sensitive render as password inputs, are omitted from WebSocket state pushes, and are excluded from `getModulesJson()` responses. Minimum viable credential handling for WiFiModule.
  *Pick up in:* [Release 2 Sprint 8](release-02.md#sprint-8).
- **FastLED integration** and a real LED driver Module.
- **rPi and Linux/Windows PC builds** added to CI.
- **3D layouts and effects.**
- **Richer module manifest** (tags, capabilities, platform constraints) — including `"platforms"` field to declare ESP32-S3/P4 requirements.
- **Runtime add/remove of modules from the UI.** *Flat API and REST endpoints addressed in [Release 2 Sprint 5](release-02.md#sprint-5--dynamic-module-management). Parent-driven child lifecycle (ProducerLayer → effects, ConsumerLayer → drivers) deferred.*
- **Workflow / prerequisite hints** — pointing the user at modules they need to configure before others can run.
- **Consolidating ModuleManager and Scheduler**, or letting one implement the other. Revisit when we have experience with both.
- **Module footprint optimization — move non-hot-path metadata to JSON only.** Sprint 5 adds `isPermanent()` as a virtual method on `StatefulModule` (Option A — class-declared). In a future release, non-hot-path properties (permanent flag, platform constraints, display label, category, capabilities) could be stripped from the compiled class and stored only in the JSON config / module manifest, reducing per-class static size. The hot path (setup/loop/teardown, controls, KvStore) stays in C++; everything else is data. *Pick up in Release 3 when module count and footprint budgets make this optimization worthwhile.*
- **Layer hierarchy** — layers containing other modules. *Addressed in [Release 2 Sprint 6](release-02.md#sprint-6--parent-child-module-hierarchy).*

- **PC/rPi native system info.** `SystemInfoModule` exposes `cpu_freq_mhz`, `cpu_cores`, `flash_size_mb`, `sdk_version`, and `chip_model`, but these are all 0 or empty on PC and rPi because the Arduino/ESP-IDF APIs are not available. On PC, `heap_free_kb`, `fps`, `uptime_s`, `firmware_version`, and `firmware_date` already work. The rest need platform-specific implementations (e.g. reading `/proc/cpuinfo` and `/proc/meminfo` on Linux, `sysctl` on macOS).
  *Pick up when:* the project runs in a permanent rPi deployment and accurate hardware metrics are needed for observability.

- **Human-readable control labels.** Currently the `key` field doubles as the UI label (e.g. `"heap_free_kb"` is displayed as-is). Adding a separate `"label"` field (e.g. `"Heap Free (KB)"`) to the control schema would let the frontend show polished names without changing JSON keys (which are a public API). Requires updating `ControlDescriptor`, `addControl()` overloads, `getSchema()`, and every `addControl()` call site.
  *Pick up when:* the module count grows and raw key names become a usability friction point in the UI.

- **String display controls not rendered in UI.** `SystemInfoModule` registers `platform_version` (and other string identity fields) as `"display"` type string controls, but the frontend's `renderControl()` currently renders all `"display"` controls as numeric fields (`toFixed(2)`). String-valued display controls (firmware version, SDK version, chip model, platform version) need a separate render path that shows the raw string value, not a number. See [design.md — Schema](../design.md#schema-v01-walking-skeleton).
  *Pick up in:* Sprint 6 or the first sprint that focuses on UI polish.

- **FreeRTOS Core 0 dispatch.** `Scheduler::cores_` vector is populated from `"core"` fields in `state/modulemanager.json` (Sprint 4) but modules are not yet dispatched to separate FreeRTOS tasks. The next step is `xTaskCreatePinnedToCore` — one task per core group, synchronised via the existing `std::atomic<Channel*>` hand-off in `ProducerLayer`. Start with the MoonLight producer/consumer split (producers on Core 1, consumers on Core 0); generalise to per-Module assignment once that runs stably. See [architecture.md — Multi-core Strategy](../architecture.md#multi-core-strategy-moonlight-model-vs-advanced-model).
  *Pick up when:* WiFiModule is stable (Core 0 is already used by WiFi; pinning consumers there needs careful priority tuning).

- **Pending-writes queue.** HTTP handler calls `setModuleControl()` while holding `controlMutex_`. Under high request rates this locks out the scheduler's `getStateJson()` call on every WS broadcast. A pending-writes queue (HTTP handler enqueues, scheduler drains at start of tick) removes the mutex from the hot path entirely.
  *Pick up when:* profiling shows mutex contention is measurable at realistic request rates.

- **ESP32 WebSocket intermittency.** After flashing, the WS connection sometimes works on first page load, then fails on F5, then works on the next F5. The pattern suggests a race between the browser's fast reconnect and the WS server's accept loop after a page reload — ESPAsyncWebServer may not fully tear down the previous connection before the new handshake arrives. Workaround: the client-side reconnect backoff (Sprint 3) reduces the visible frequency. Root cause needs confirmation with a packet capture or more aggressive reconnect testing.
  *Pick up when:* a reliable repro sequence is found; add a hardware-in-the-loop integration test that F5-reloads the page and asserts the WS connects within 3 s.

- **ESP32-S3 N16R8 board support.** Add a `[env:esp32s3_n16r8]` PlatformIO environment for the ESP32-S3 N16R8 (16 MB flash, 8 MB PSRAM). Verify PSRAM initialisation, adjust flash/RAM budget expectations, add to the CI matrix and board farm scripts. See [architecture.md — Platform Targets](../architecture.md#platform-targets) and [implementation.md — Multi-board CI](../implementation.md#multi-board-ci).
  *Pick up when:* the physical N16R8 board is available for testing.

- **Board farm port management.** `platformio.ini` hardcodes `upload_port` / `monitor_port`; `.claude/esp32_port` stores the current session's port separately. As the farm grows, a `scripts/detect-ports.sh` should enumerate connected boards (by USB descriptor or udev rule), write a `ports.json` listing each board's port, variant, and name, and let flash/monitor commands select by name or index. See [implementation.md — Port discovery](../implementation.md#multi-board-ci).
  *Pick up when:* a second board is added to the farm.

### Deferred frontend improvements

- **WebSocket pause when browser tab is hidden.** When the page is not visible (`document.hidden`), the server continues pushing frames that the browser queues but the UI never renders — wasting bandwidth and ESP32 CPU. Use the Page Visibility API (`visibilitychange` event) to pause WS frame processing while hidden and resume on focus. For ESP32 bandwidth budgets, closing and reopening the connection is an option; the existing reconnect backoff handles re-establishment. See [design.md — WebSocket Bandwidth Management](../design.md#websocket-bandwidth-management).
  *Pick up when:* the first user reports bandwidth or battery impact from background tabs, or when preview pixel frames make the WS stream meaningfully large.

- **Alternative frontend technologies** — Svelte 5 (compiled, reactive, rich component ecosystem including folder trees and node-graph views; requires Node.js in build pipeline) and CDN-hosted widget libraries (e.g. jqWidgets, Alpine.js; require client internet access, not suitable for standalone ESP32 operation). Evaluate with flash cost measurements when the plain HTML frontend becomes a scaling bottleneck.
- **Navigation structure beyond flat list** — a menu or tab bar grouping modules by `category`, collapsible sections, or a sidebar. Pick up when the module count makes the flat list unwieldy (rule of thumb: >10 active modules on a single page).
- **Live control values on page load** — `GET /api/modules` currently returns the last-saved value from `state/<id>.json`. Returning the truly live in-memory field value requires either a synchronous read from the scheduler hot path (lock concerns) or routing through the WebSocket push path.
- **CMake auto-rebuild of the frontend** — wire the `frontend_bundle.h` generator as a CMake `DEPENDS` target so any change to `src/frontend/` triggers a rebuild without a manual step. Low priority while the frontend is small; add when frontend edits are frequent.
- **Frontend source maps** — embed the original JS source in the bundle via a `DEBUG_FRONTEND` CMake option to enable readable DevTools stack traces and breakpoints. Add when debugging the frontend becomes recurring friction.
