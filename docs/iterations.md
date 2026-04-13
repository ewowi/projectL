# projectMM — Iterations

> This document is the project log. It records how we work, what has been deferred, and the history of open questions and their answers across iteration cycles. Vision, principles, and system overview live in the [home page](index.md); architecture, design, and implementation details live in their respective documents.

---

## Project Kick-off

*The original brief that started projectMM, rephrased for clarity.*

Build a new open-source software product from scratch. The process is iterative: each cycle takes ideas from any level of abstraction — vision down to implementation detail — and refines them into decisions captured across four living documents: architecture, design, implementation, and standards & guidelines. Each iteration closes with a *Questions and Suggestions* section that seeds the next cycle.

**Platform and runtime requirements from day one:**

- Multi-platform: PC, Raspberry Pi, and MCU (ESP32) as peer targets.
- Minimal code footprint — the base system must run on small, resource-constrained devices.
- A hot path: a deterministic, high-frequency execution loop at the core of the runtime.
- Modular, composable units of functionality (originally described as "nodes and noodles").
- Support for process flows: modules connected into pipelines.
- External libraries sourced from GitHub where they earn their place.

**Engineering practices from day one:**

- Automated testing and CI/CD across all target platforms.
- AI agents as first-class participants in the development workflow.
- Code written to be understandable by humans (not just executable by machines).
- Integrated documentation (MkDocs) living alongside the code.

**Interface targets:**

- Backend and frontend, both desktop and mobile.
- Open source, hosted on GitHub (or equivalent).

---

## Style

This document uses **we** throughout (not "I"). projectMM is intended as a community project from day one, and the voice should reflect that. Personal anecdotes and single-maintainer history belong in the Background section of the home page, framed as *learnings*, not as authorship.

---

## Standards and Guidelines

The dedicated [Standards and Guidelines](standards-and-guidelines.md) document was added in iteration 3. It covers coding standards for C/C++ and JS, the anti-debt checklist, the human/AI readability rule, non-trivial testing, AI workflow rules, and the contribution workflow.

---

## Development Process

- **Iterative cycles.** Each cycle begins by reviewing the previous cycle's *Questions and Suggestions* section and closes by writing a new one.
  - **Processing a Q&S cycle:** Answers are written directly into the relevant Q&S section of this document. Once complete, prompt with: *"Answers to Questions and Suggestions of iteration X have been added in their section in iterations.md. Please review the answers, move each one to the appropriate document (architecture, design, implementation, or standards and guidelines) or to the Parking Lot, compact the Q&S section into a reference map with links following the pattern of Questions and Suggestions 1, and add a new Questions and Suggestions section for the next iteration."*
- **Top-down refinement.** Ideas flow from vision → architecture → design → implementation, with each layer free to push back on the one above.
- **Version control.** GitHub is the primary host. The repository is [ewowi/projectMM](https://github.com/ewowi/projectMM) (will be moved/renamed to projectMM under MoonModules when appropriate).
- **CI/CD.** Automated build, test, and (where possible) deploy across PC, rPi, and ESP32.
- **Automated testing.** Unit, integration, and hardware-in-the-loop. Coverage is part of the definition of done.
- **AI in the workflow.** Code generation and review are AI-assisted. We stay tool-agnostic: currently Claude Code for generation and CodeRabbit for PR review, with active experiments on others (e.g. Mistral Devstral).

---

## Parking Lot

Items raised but deferred to a later cycle. Each entry notes **when** it should be picked up, so a parked item is not the same as a forgotten one.

- **Supersync.** Multi-instance synchronization inspired by drone swarms. Levels: passive mirror, active control, group control, shared processing with synchronized clocks. Includes discovery (mDNS / MQTT / explicit config) and clock sync scheme — both deferred: not needed for the first walking skeleton. See [architecture.md](architecture.md#inter-instance-synchronization-supersync).
  *Pick up when:* a single-instance runtime is stable on all three platforms and real users start running more than one device together.
- **Installer / updater.** Easy first install and in-place upgrade across platforms. See [implementation.md](implementation.md#installer--updater).
  *Pick up when:* the first demo runs end-to-end and we want external contributors to try it without a build toolchain.
- **REST and MQTT endpoints.** External control surface. See [architecture.md](architecture.md#control-interfaces) and [integration table](architecture.md#integration-with-home-automation-ecosystems).
  *Pick up when:* the first Module publishes stable JSON state; REST is the first transport, MQTT follows once Home Assistant integration is on the table.
- **Hardware-in-the-loop testing.** Automated deployment to real devices and observation of their output. See [implementation.md](implementation.md#testing).
  *Pick up when:* PC native tests and a simulator (Wokwi or WASM) have stopped catching regressions that hardware does.
- **ESP-IDF vs Arduino framework.** Affects FastLED compatibility. See [implementation.md](implementation.md#esp-idf-vs-arduino-framework).
  *Pick up when:* the first ESP32 build is needed for the walking skeleton — the answer gates the light driver story.
- **State pub/sub implementation.** Lightweight publish/subscribe mechanism to replace ESP32-sveltekit's StatefulService. Three candidates on the table: callback list, observer pattern, event queue (or a hybrid). See [architecture.md](architecture.md#state-persistence).
  *Pick up when:* the first Module needs to react to state changes from a second source (UI plus REST, or UI plus another Module). Until then, direct reads are enough.
- **Domain / site hosting.** `moonmodules.org/projectMM` as an initial home, with a possible rename later.
  *Pick up when:* the project name is final and we are ready to publish the docs under MoonModules.
- **Final project name.** projectMM is a working title.
  *Pick up when:* a proof of concept runs on all three platforms — naming after something real is easier than naming a promise.
- **Repository move.** Transfer from `ewowi/projectMM` to `MoonModules/projectMM`. See [architecture.md](architecture.md#platform-targets).
  *Pick up when:* the project name is final **and** a proof of concept runs on all platforms with CI/CD in place.

---

## Questions and Suggestions 1

*These questions drove iteration 1. Each answer has been folded into the relevant documents; this list is now a reference map.*

1. **Project name** — Renamed to **projectMM** (MoonModules); temporary. → *[Parking Lot](https://ewowi.github.io/projectMM/iterations/#parking-lot)*
2. **Unit of modularity** — Dropped "nodes and noodles" as a name. The unit is a modular piece of functionality with a setup/loop lifecycle, generic enough to cover LED effects, audio processing, sensor pipelines, and other repeating processes. Currently called **Module**. → *[Architecture](architecture.md), [Design](design.md)*
3. **Hot path** — Defined as running all active Module loops and driving their output (e.g. LEDs) as fast as possible. → *[Architecture](architecture.md)*
4. **Platform priority** — ESP32 for historical reasons, but slow to iterate on due to flashing; PC is strongly desirable for fast iteration; rPi is a middle-ground candidate when ESP32 CPU is insufficient. All three are peer targets. → *[Architecture](architecture.md)*
5. **Frontend framework** — Preference for no framework: HTML/CSS/JS driven by JSON metadata from each Module. Reactivity (à la Svelte) only if proven necessary. → *[Design](design.md)*
6. **Backend language** — C/C++ confirmed, with openness to alternatives. → *[Design](design.md)*
7. **Documentation tool** — MkDocs confirmed, open to alternatives. → *[Implementation](implementation.md)*
8. **License** — GPL-3.0 for now, open to alternatives. → *Already applied to the repository*
9. **Contribution model** — Open community contributions from the start. Explicit goal: lower the barrier for new contributors (human and AI). → *Standards and Guidelines (above)*
10. **AI agents scope** — Code generation (Claude Code), PR review (CodeRabbit), tool-agnostic. → *Development Process (above)*

**Additional items raised in this cycle** (folded in or parked):

- Test and simulation tooling (Wokwi, WASM, native tests) → *[Implementation](implementation.md)*
- Candidate libraries (FastLED, ArduinoJson, ESPAsyncWebServer) → *[Implementation](implementation.md)*
- ESP-IDF vs Arduino framework → *[Implementation](implementation.md), [Parking Lot](https://ewowi.github.io/projectMM/iterations/#parking-lot)*
- Installer → *[Parking Lot](https://ewowi.github.io/projectMM/iterations/#parking-lot)*
- REST/MQTT endpoints → *[Parking Lot](https://ewowi.github.io/projectMM/iterations/#parking-lot)*
- Supersync (multi-instance synchronization) → *[Parking Lot](https://ewowi.github.io/projectMM/iterations/#parking-lot)*
- Why we are starting from scratch → *[Home](index.md)*
- Avoiding technical debt → *[Home](index.md)*
- MCU flash/heap constraints → *[Home](index.md), [Design](design.md)*

---

## Questions and Suggestions 2

*Answered in iteration 2. Each answer has been folded into the relevant documents; this list is now a reference map.*

### Naming and scope
1. **Module naming** — **Module** confirmed as the single concept. MoonLight's Module/Node duality is unified: everything is a Module; hot-path vs background is a scheduling property. Modules can declare ordering dependencies. → *[Design: Naming the Unit](design.md#naming-the-unit-module)*
2. **Entry domain framing** — Light control (LEDs and other lights, GPIO or network) kept as entry domain. Light-specific and light-independent code kept strictly separated. → *[Home](index.md), [Architecture](architecture.md)*

### Runtime and architecture
3. **Concurrency model** — Producer/consumer model adopted: effects on one core/thread, drivers on another; double-buffered. Proven in MoonLight. → *[Architecture: Concurrency Model](architecture.md#concurrency-model)*
4. **Inter-module communication** — Still open. Constraint: fast and small, hot-path compatible. → *[Architecture: Open Questions](architecture.md#open-architectural-questions)*
5. **State persistence** — LittleFS on ESP32 confirmed. Lightweight publish/subscribe needed to replace ESP32-sveltekit's StatefulService. → *[Architecture: State Persistence](architecture.md#state-persistence)*
6. **Hot-reload** — Confirmed. Class-based: memory claimed in `setup()`, freed in `teardown()`. Only active Modules consume memory. → *[Design: Module Lifecycle](design.md#module-lifecycle)*

### Frontend
7. **JSON schema** — Schema-first confirmed. Generic interpreter code renders it from the start. → *[Design: UI Description](design.md#ui-description--json-from-the-backend)*
8. **Frontend serving** — Runtime always serves the frontend. External hosts can also connect. All state changes handled by the state model. → *[Design: Frontend Approach](design.md#frontend-approach)*
9. **Mobile** — Responsive web UI; mobile detection gives a simplified interface. Native apps use REST/MQTT. → *[Design: Frontend Approach](design.md#frontend-approach)*

### Process and community
10. **First contribution** — Effect module (lights), GPIO blink (general node), ethernet/file manager (general module). → *[Architecture: Modules](architecture.md#modules)*
11. **AI vs human readability** — No divergence: human readability first (document classes, variables, functions inline). AI follows from that. → *Standards and Guidelines*
12. **Repository move** — Deferred until a proof of concept runs on all platforms with automated testing and CI/CD. → *Parking Lot*

### Implementation
13. **Primary dev platform** — PC first for iteration 1; ESP32 online in iteration 2. → *[Implementation: Build](implementation.md#build-and-cross-compilation)*
14. **ESP-IDF vs Arduino** — Favor ESP-IDF (especially for ESP32-P4). Platform abstraction layer bridges ESP-IDF/Arduino on ESP32 and ESP32/rPi/PC. → *[Implementation: ESP-IDF](implementation.md#esp-idf-vs-arduino-framework)*

---

## Questions and Suggestions 3

*Answered in iteration 3. Each answer has been folded into the relevant documents; this list is now a reference map.*

### Architecture
1. **Platform abstraction layer design** — Two decoupled axes (ESP-IDF/Arduino on ESP32; ESP32/rPi/PC across platforms). Starting reference: MoonLight's `pal.h` / `pal_espidf.cpp`. Hot-path overhead kept in check with `inline` wrappers on ESP32. PAL doubles as a testing seam, enabling non-trivial tests on PC without hardware. → *[Implementation: Platform Abstraction Layer](implementation.md#platform-abstraction-layer)*
2. **Inter-module communication** — **Channels array** on producers and consumers with a blending step, carried forward from MoonLight, for hot-path bulk data. Generic typed values go through a shared-data mechanism; MoonLight's SharedData is the reference, a cleaner replacement is still open. → *[Architecture: Inter-module Communication](architecture.md#inter-module-communication)*
3. **State pub/sub implementation** — Parked. Three candidates documented (callback list, observer pattern, event queue). → *[Parking Lot](https://ewowi.github.io/projectMM/iterations/#parking-lot)*
4. **Module ordering and connections** — Sequential ordered list (reorderable from UI), optionally refined by small successors/predecessors tables on each Module. → *[Architecture: Module Ordering and Connections](architecture.md#module-ordering-and-connections)*
5. **Hot path budget and measurement** — Default policy: run as fast as possible. Soft target 20 ms/50 Hz (MoonLight experience). Per-Module timings published to the frontend. Enforcement (skip, soft cap, hard cap) deferred; log-only for now. → *[Architecture: Tick rate and budget](architecture.md#tick-rate-and-budget)*
6. **Double-buffer layout** — Dynamically sized at startup to keep heap free on small devices. See also the channels array model. → *[Architecture: Inter-module Communication](architecture.md#inter-module-communication)*

### Implementation
7. **Minimal first-demo scope** — Confirmed: scheduler + one effect Module + one output driver + web UI serving JSON controls. → *[Implementation: First Demo Scope](implementation.md#first-demo-scope)*

### Process
8. **Standards and Guidelines document** — Written now. → *[Standards and Guidelines](standards-and-guidelines.md)*

**Additional items raised in this cycle** (folded in or parked):

- Electron as a PC runtime or companion target → *[Implementation: Desktop Packaging: Electron](implementation.md#desktop-packaging-electron)*
- Parking Lot entries now have links and a "pick up when" advice → *[Parking Lot](#parking-lot)*
- Comparison with Tasmota, WLED, MoonLight, ESPHome → *[Architecture: Related Projects](architecture.md#related-projects)*
- Integration with Home Assistant / Matter / Zigbee → *[Architecture: Integration with Home Automation Ecosystems](architecture.md#integration-with-home-automation-ecosystems)*

---

## Questions and Suggestions 4

*Answered in iteration 4. Each answer has been folded into the relevant documents; this list is now a reference map. The combined scope is larger than a single iteration, so iteration 5 splits it into phases — see [Iteration 5 — Phased Plan](#iteration-5--phased-plan).*

### Architecture
1. **Generic shared-data replacement** — Typed **key/value table** with fixed-size slots. Best compromise between richness and hot-path speed. → *[Architecture: Inter-module Communication](architecture.md#inter-module-communication)*
2. **Supersync discovery and clock sync** — Not needed for the first implementation. Parked together with the rest of Supersync. → *[Parking Lot](#parking-lot)*
3. **Walking skeleton data flow** — 2D sine effect Module (producer) writes into a channels array of plain RGB structs; previewer Module (consumer) reads the same array and streams it to a WebGL previewer in the served frontend. Pointer hand-off, parallel execution via double buffer. Library-free for now (no FastLED yet). 3D and FastLED are later. → *[Implementation: First Demo Scope — Walking Skeleton](implementation.md#first-demo-scope--walking-skeleton)*

### Design
4. **JSON schema v0.1** — Control types slider/color/select, versioned from day one. Walking skeleton controls: effect `frequency` + `amplitude` sliders, previewer `zoom` slider. Per-Module timing fields added to the state channel. → *[Design: Schema v0.1](design.md#schema-v01-walking-skeleton)*
5. **Module manifest** — Start with **name only**. Tags, capabilities, platform constraints, dependencies are added when the first Module needs them. → *[Design: Schema v0.1](design.md#schema-v01-walking-skeleton)*

### Implementation
6. **PC output driver for the first demo** — WebGL previewer in the served frontend, driven by the previewer Module. Both Modules render their name and JSON controls. → *[Implementation: Walking Skeleton](implementation.md#first-demo-scope--walking-skeleton)*
7. **CI matrix for iteration 4** — PC macOS native + one ESP32 build (`esp32dev` / ESP32-D0). → *[Implementation: CI Matrix](implementation.md#ci-matrix)*
8. **Measurement harness** — ESP32 cycle counter converted via CPU frequency; `std::chrono::steady_clock` on PC/rPi. Conversion lives in the PAL so Modules see the same unit everywhere. → *[Implementation: Hot-path Measurement Harness](implementation.md#hot-path-measurement-harness)*

### Process
9. **Definition of done for a Module** — Tests, doc page, JSON schema, footprint. → *[Standards and Guidelines: Definition of Done](standards-and-guidelines.md#definition-of-done-for-a-module)*
10. **Footprint budgeting** — Automated CI report with delta-vs-main on every PR. → *[Standards and Guidelines: Footprint Budgeting](standards-and-guidelines.md#footprint-budgeting), [Implementation: CI/CD](implementation.md#ci--cd)*

**Additional items raised in this cycle** (folded in):

- **doctest** as the unit/integration test framework, running in CI — single-header, supports PC/rPi/ESP32, already proven in MoonLight. → *[Implementation: Test Framework](implementation.md#test-framework)*

---

## Iteration 5 — Phased Plan

Iteration 4's answers describe a complete walking skeleton. That is more than one iteration's worth of work, so iteration 5 executes it in phases, simple to complex. **Every phase ends with tested and documented code** — no phase merges without doctest cases and a doc page. doctest runs in CI on the iteration-4 matrix (macOS native + `esp32dev`) from phase 1 onward.

### Phase 1 — Hello, scheduler ✅

**Goal:** the smallest thing that proves the toolchain works end to end.

- A `main` entry point on PC that prints `"projectMM hello"` and exits.
- Project layout frozen: `src/core/`, `src/modules/`, `src/frontend/`, `tests/`, `docs/modules/`.
- CMake build for PC (macOS).
- PlatformIO or ESP-IDF build for `esp32dev`, producing a binary that boots and logs `"projectMM hello"` over UART.
- doctest wired in; one trivial test runs and passes in CI on both targets.
- GitHub Actions workflow building both targets and running the PC test suite.
- Doc page: `docs/modules/index.md` placeholder + a short "how to build" page.

**Done when:** a green CI run on a fresh clone, no Modules yet.

**Result (commit `4d853d9`):** CI green. Build logs: [build-logs/build-pc.log](../build-logs/build-pc.log), [build-logs/build-esp32.log](../build-logs/build-esp32.log). Git hooks auto-installed via CMake (PC) and PlatformIO `extra_scripts` (ESP32).

### Phase 2 — The Module lifecycle ✅

**Goal:** one Module the scheduler can call.

- `Module` base class with `setup()`, `loop()`, `teardown()`.
- Scheduler that registers Modules, calls `setup()` once, `loop()` in a tight cycle, `teardown()` on shutdown.
- A single **HelloModule** that increments a counter in `loop()` and logs every N ticks.
- Hot-path measurement harness (cycle counter on ESP32, `steady_clock` on PC) reporting per-Module ms and FPS to the log.
- doctest: create/setup/loop-N/teardown cycle asserts zero residue.
- Doc page for HelloModule.

**Done when:** HelloModule runs on both targets and timings are printed.

**Result:** 4 doctest cases, 14 assertions, all passing ([build-logs/run-tests.log](../build-logs/run-tests.log)). PC timing table in [build-logs/run-pc.log](../build-logs/run-pc.log). ESP32: 52 000 fps, RAM 4.2%, Flash 11.0% ([build-logs/run-esp32.log](../build-logs/run-esp32.log), [build-logs/build-esp32.log](../build-logs/build-esp32.log)). HelloModule doc: [docs/modules/hello-module.md](modules/hello-module.md).

### Phase 3 — Channels array and the first effect

**Goal:** producer/consumer hand-off with real pixel data.

- Plain `RGB` struct (no FastLED yet).
- Channels array type, allocated in `setup()`, freed in `teardown()`, dynamically sized.
- Layer metadata struct with `width` and `height` (2D only; 3D later).
- **SineEffectModule** (producer) — writes a 2D sine pattern into its channels array using two internal parameters: `frequency` and `amplitude`.
- **PreviewModule** (consumer) — reads from the producer's channels array via a pointer hand-off. No UI yet; just logs a checksum of the frame.
- Double-buffer wiring so producer and consumer can run on separate threads/cores.
- doctest: sine output is deterministic for fixed inputs; consumer sees the buffer the producer wrote.
- Doc pages for both Modules.

**Done when:** producer and consumer run in parallel and the consumer's checksum matches the producer's frame.

**Result:** 7 doctest cases, 23 assertions, all passing ([build-logs/run-tests.log](../build-logs/run-tests.log)). PC: SineEffectModule ~203 K fps, PreviewModule ~6.5 M fps ([build-logs/run-pc.log](../build-logs/run-pc.log)). ESP32: SineEffectModule ~257 fps (3.9 ms, FPU sine over 16×16), PreviewModule ~48 K fps; RAM 4.2%, Flash 11.4% ([build-logs/run-esp32.log](../build-logs/run-esp32.log)). HelloModule kept alongside the new modules.

**Note:** initial goals passed, but follow-up commits are expected that only became apparent once multiple modules were running together.

### Phase 4 — JSON schema and the served frontend

**Goal:** a human-visible walking skeleton.

- JSON schema v0.1 as described in [design.md](design.md#schema-v01-walking-skeleton): `id`, `name`, controls (slider/color/select), state channel, timing fields. Versioned (`"schema": "0.1"`).
- HTTP server in the runtime serving a static HTML/CSS/JS frontend.
- Frontend fetches each active Module's JSON, renders its name and controls generically.
- SineEffectModule exposes `frequency` and `amplitude` sliders; PreviewModule exposes a `zoom` slider.
- WebSocket pushes live state (including per-Module timings) to the frontend.
- **WebGL previewer** in the frontend renders the PreviewModule's RGB grid.
- doctest: schema serialization round-trips; state updates propagate.
- Doc pages updated with screenshots of the served UI.

**Done when:** opening the PC binary's served URL shows a live 2D sine effect with working sliders and a live FPS readout.

### Phase 5 — Key/value shared data and a second effect

**Goal:** exercise the inter-module communication layer beyond the channels array.

- Typed key/value table with fixed-size slots.
- A second effect Module that reads a value from the key/value table and writes its own channels array (e.g. brightness modulation driven by a shared scalar).
- Footprint CI report goes live: delta-vs-main on `esp32dev` flash and heap, posted to the PR.
- doctest: key/value table get/set semantics, overflow behavior.
- Doc page for the second effect and a short key/value usage note.

**Done when:** two effect Modules share a value through the key/value table, and the footprint report comments on a test PR.

### Deferred to Iteration 6 or later

- FastLED integration and a real LED driver Module.
- rPi and Linux/Windows PC builds added to CI.
- 3D layouts and effects.
- Richer module manifest (tags, capabilities, platform constraints).
- Anything on the [Parking Lot](#parking-lot) that is not explicitly pulled into phase 5.