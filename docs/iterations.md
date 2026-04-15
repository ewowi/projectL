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
- **Health check RAM footprint.** Each module implementing `healthReport()` carries a `char[64]` buffer (~64 B / ~80 B on ESP32). At 10+ modules this adds 640–800 B of static RAM. The fix is to pass a shared Scheduler-owned scratch buffer instead (`void healthReport(char* buf, size_t len)`), eliminating all per-module allocations. See [Build and Runtime — Parking Lot](modules/build-and-runtime.md#parking-lot-health-check-ram).
  *Pick up when:* Phase 7 (`StatefulModule` serialisation) is now complete — the prerequisite is met. Address in the next iteration.
- **Graceful shutdown / forced teardown on ESP32.** `teardown()` is never called during normal Arduino operation — the device loops forever. `saveAllState()` is therefore called at the end of `setup()` to persist initial props on first boot. This covers the startup case but not runtime control changes: if a user changes a slider mid-session and the device power-cycles, the change is lost.
  *Easy fix in place:* `mm.saveAllState()` at end of `setup()` — initial state always persisted.
  *Pick up when:* Phase 8 adds live control mutation. At that point, wire a **dirty-flag + debounce timer** (e.g. save 2 s after the last change) into the live-mutation path so flash writes are batched, not one-per-keypress. Also call `saveAllState()` inside a REST `/restart` handler before `ESP.restart()`.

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
7. **Minimal first-demo scope** — Confirmed: scheduler + one effect Module + one output driver + web UI serving JSON controls. → *[Implementation: First Demo Scope](implementation.md#first-demo-scope--walking-skeleton)*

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

## Iteration 5 — Phased Plan {#iteration-5--phased-plan}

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

**Result (commit `4d853d9`):** CI green. Build logs: [build-logs/build-pc.log](https://github.com/ewowi/projectMM/blob/main/build-logs/build-pc.log), [build-logs/build-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/build-esp32.log). Git hooks auto-installed via CMake (PC) and PlatformIO `extra_scripts` (ESP32).

### Phase 2 — The Module lifecycle ✅

**Goal:** one Module the scheduler can call.

- `Module` base class with `setup()`, `loop()`, `teardown()`.
- Scheduler that registers Modules, calls `setup()` once, `loop()` in a tight cycle, `teardown()` on shutdown.
- A single **HelloModule** that increments a counter in `loop()` and logs every N ticks.
- Hot-path measurement harness (cycle counter on ESP32, `steady_clock` on PC) reporting per-Module ms and FPS to the log.
- doctest: create/setup/loop-N/teardown cycle asserts zero residue.
- Doc page for HelloModule.

**Done when:** HelloModule runs on both targets and timings are printed.

**Result:** 4 doctest cases, 14 assertions, all passing ([build-logs/run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log)). PC timing table in [build-logs/run-pc.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-pc.log). ESP32: 52 000 fps, RAM 4.2%, Flash 11.0% ([build-logs/run-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-esp32.log), [build-logs/build-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/build-esp32.log)).

### Phase 3 — Channels array and the first effect ✅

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

**Result:** 7 doctest cases, 23 assertions, all passing ([build-logs/run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log)). PC: SineEffectModule ~203 K fps, PreviewModule ~6.5 M fps ([build-logs/run-pc.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-pc.log)). ESP32: SineEffectModule ~257 fps (3.9 ms, FPU sine over 16×16), PreviewModule ~48 K fps; RAM 4.2%, Flash 11.4% ([build-logs/run-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-esp32.log)).

**Note:** initial goals passed. Follow-up analysis in [Iteration 6](#iteration-6--analysis-follow-up-to-phase-3); the reworked plan that consumes it is in [Iteration 7](#iteration-7--phased-plan-layer-refactor-and-runtime-introspection).

---

## Iteration 6 — Analysis (follow-up to phase 3) {#iteration-6--analysis-follow-up-to-phase-3}

Running three modules together in phase 3 surfaced four architectural questions that the walking-skeleton spec did not answer. Iteration 6 is a **docs-only** iteration: each topic gets a one-paragraph summary below and a pointer to the architecture, design, or implementation document where the decision is written down in full. Iteration 7 then reworks the phased plan to execute on those decisions.

### 1. Module configuration and lifetime — ModuleManager vs Scheduler

**Problem:** `main.cpp` currently hardcodes the module list via `scheduler.add()` calls. Production users will add, remove, and reorder modules at runtime from the UI, and the list must survive restarts.

**Decision:** introduce a **ModuleManager** module — a Module whose job is to own the persistent module configuration (a JSON document), instantiate concrete modules from it, and call `scheduler.add()` during its own `setup()`. The Scheduler stays a minimal execution engine. Kept separate from the Scheduler on purpose; consolidation is an explicit future option, not a goal. See [architecture.md — Module kinds and the ModuleManager](architecture.md#module-kinds-and-the-modulemanager).

**Module kinds.** The follow-up also introduces a distinction between **system modules** (always loaded: AP/WiFi, status, firmware update, ModuleManager itself) and **application modules** (user-configured: effects, layers, drivers). This is a lifecycle property, not a subclass — both kinds implement the same `Module` interface. Recorded in the same section.

### 2. Module arguments — Controls and data flow

**Problem:** `SineEffectModule` currently takes `width`, `height`, `frequency`, `amplitude` as constructor arguments. Under UI-driven configuration, the constructor cannot be the source of these values.

**Decision:** split a module's parameters into two kinds:

- **Controls** — values with a default, persisted, mutable at runtime from the UI. `frequency`, `amplitude` fall here.
- **Data-flow inputs** — values provided by another module at runtime via Layers. `width`, `height` fall here — they come from the Layer a module writes into.

Modules are **default-constructible**. Controls are loaded from storage and data-flow inputs are wired by the ModuleManager *before* `setup()` is called. See [design.md — Module Controls and Data Flow](design.md#module-controls-and-data-flow).

### 3. RGB, Channel, and the Layer concept

**Problem:** `src/core/RGB.h` and `src/core/Channel.h` are domain-specific (light). The architecture document already commits "the core knows nothing about LEDs" — these types violate that commitment.

**Decision:** introduce a **Layer** module type that owns a channels array. Effects write into a layer; consumers read from a layer. `RGB` and `Channel` move out of `src/core/` and into the Layer module's files. Two concrete working-name subtypes are expected:

- **ProducerLayer** — what an effect writes into. Multiple instances possible.
- **ConsumerLayer** — what a preview or driver module reads from. Multiple instances possible (e.g. one for RGB output, one for RGBW).

These names are working names and may be renamed later. They were chosen over MoonLight's "physical layer" / "logical layer" because *physical* implies hardware that is not involved yet, and *producer/consumer* matches the existing [concurrency model](architecture.md#concurrency-model). Whether a Layer can contain other modules (hierarchy) is parked until a concrete use case demands it. See [architecture.md — Inter-module Communication](architecture.md#inter-module-communication) and [implementation.md — Project layout and domain types](implementation.md#project-layout-and-domain-types).

### 4. Dependency wiring — PreviewModule should not hold a SineEffectModule

**Problem:** `PreviewModule` currently holds a `SineEffectModule*`. At runtime, a Sine effect is not a prerequisite for previewing — a preview should show whatever is on the output, which is a blend of however many effects are configured.

**Decision:** introduce a **blend step** that combines all ProducerLayer channels into the active ConsumerLayer(s). `PreviewModule` (and later any driver module) reads from a ConsumerLayer, never from a specific effect. Blending lives on the ConsumerLayer itself — it pulls from all ProducerLayers during its own `loop()`, which keeps the Scheduler agnostic and co-locates blending logic with the layer that owns the output buffer. Revisit if blending ever needs cross-layer awareness. See [architecture.md — Inter-module Communication](architecture.md#inter-module-communication).

### 5. Module state — persistence and change notification

**Problem:** phase 3 modules hold their configurable values as plain fields. There is no mechanism to save them across restarts, and no mechanism for one Module to observe another Module's state changes — or for the frontend to see a control change that originated from MQTT.

**Decision:** each Module owns a JSON-serializable **state blob** (controls plus any runtime fields it chooses to expose). The runtime — not the Module — persists this blob to the filesystem on change and restores it on load, and propagates changes through a lightweight **publish/subscribe mechanism** so any interested party (the frontend, other Modules, external transports) is notified when a value mutates, regardless of whether the mutation originated in the UI, in REST, in MQTT, or in the Module itself. Modules do not read/write the filesystem for their own state and do not call subscribers directly — they mutate their state field and the runtime does the rest. See [architecture.md — State Persistence](architecture.md#state-persistence).

**Phasing.** State persistence is introduced in **iteration 7 phase 5** (the ModuleManager already needs to persist the module list and controls, so extending it to cover arbitrary module state is a small increment). The publish/subscribe side lands in **iteration 7 phase 6**, where the first real subscriber — the WebSocket state stream to the frontend — goes live. Cross-Module subscriptions become useful once phase 7 introduces a second effect; richer semantics (batching, filtering, priority) are deferred to iteration 8 and only tackled if real workloads demand them.

---

## Iteration 7 — Phased Plan (Layer Refactor and Runtime Introspection) {#iteration-7--phased-plan-layer-refactor-and-runtime-introspection}

Iteration 6's decisions reshape iteration 7 into three phases (4–6). Phase 4 is the Layer refactor (complete ✅). Phases 5–6 address runtime introspection and testing (memory logging, health checks). The original phases 5–7 move to Iteration 8.

### Phase 4 — Layer refactor ✅

**Goal:** remove domain-specific types from `src/core/` and replace direct module references with Layer references.

- Create a Layer module area (working name `src/modules/layer/`). Move `RGB.h` and `Channel.h` there.
- Introduce `ProducerLayer` and `ConsumerLayer` module types.
- Refactor `SineEffectModule` to write into a ProducerLayer instead of holding its own buffers.
- Refactor `PreviewModule` to read from a ConsumerLayer instead of holding a `SineEffectModule*`.
- `ConsumerLayer::loop()` blends all registered ProducerLayers into its own channels array.
- doctest: blend math with one and multiple producers; zero-residue on layer teardown; `PreviewModule` sees the blended result.
- Doc pages for `ProducerLayer` and `ConsumerLayer`. Update `SineEffectModule` and `PreviewModule` pages.

**Done when:** the phase 3 demo still runs end-to-end, but routed through layers, and no module holds a pointer to a concrete sibling module type.

**Results:** 13 test cases, 86 assertions, all passing. PC tick rate ~434 K fps (5 modules). `RGB` and `Channel` live in `src/modules/layer/`; `src/core/` contains no domain types. Logs: [build-logs/run-pc.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-pc.log), [build-logs/run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log).

**Follow-up (now phases 5–6):** Two feature requests emerged during phase 4:
- Memory introspection logging — extend scheduler to report total/used/free memory (split by type: RAM, PSRAM on ESP32, filesystem space) alongside the existing timing metrics. (Phase 5)
- Automated health checks — extend per-module state reporting for automated testing (e.g. every 10 seconds for the first minute), to prove end-to-end correctness (effect writes pixels, previewer receives blended pixels). (Phase 6)

### Phase 5 — Runtime Introspection (Memory and Filesystem Logging) ✅

**Goal:** extend the runtime's observability beyond timing — add memory and filesystem metrics to every logging event.

- Scheduler collects memory stats each tick: total/used/free for RAM, plus PSRAM on ESP32 (via `ESP.getFreePsram()` etc.; on PC a stub that reports total heap via standard allocator).
- Filesystem stats: total/used/free capacity (via LittleFS on ESP32, `statvfs` on PC/rPi).
- Metrics published alongside per-Module timings in the state JSON or as separate logging lines.
- Platform abstraction layer provides a unified API; platform-specific implementations handle ESP32 vs PC differences.
- doctest: memory reporting on PC and ESP32 (or simulated); zero-residue on teardown (memory must return to baseline after a module is unloaded).
- Update doc pages with example output.

**Done when:** `scheduler.printTimings()` output includes a memory summary line; memory stats are recorded in [build-logs/run-pc.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-pc.log) and [build-logs/run-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-esp32.log).

**Results:** 3 new doctest cases cover MemoryStats functionality. PC output now shows filesystem usage in `printTimings()`. Phase details consolidated in [Build and Runtime Results](modules/build-and-runtime.md).

### Phase 6 — Automated Health Checks (Module State Reporting for Testing) ✅

**Goal:** provide a testable view of module state so automated suites can prove end-to-end correctness without GUI interaction.

- Each Module can declare a **health check** — a lightweight snapshot of state that is logged periodically (default: every 10 seconds for the first 60 seconds after boot).
- Example: `SineEffectModule` health check reports the frame checksum and tick count; `PreviewModule` reports the checksum of the last blended frame it saw.
- Health check snapshots are written to the same log file or a dedicated test log, in a machine-readable format (JSON or colon-delimited key=value).
- A simple validator can then check: "did SineEffect produce frames?" "did PreviewModule receive them?" "do checksums match?" proving the pipeline works.
- Configurable: health check interval and duration via `setHealthInterval()`.
- doctest: health check serialization, interval timing, zero-residue on teardown.

**Done when:** running the test suite produces a machine-readable log that proves frame data flows from SineEffect → ConsumerLayer → PreviewModule; a validator script reads this log and confirms success.

**Results:** 5 new doctest cases (21 total, 102 assertions). `HEALTH module=SineEffectModule tick=N checksum=M` output verified matching on PC and ESP32 (~10 s intervals). `Module Sizes` table printed alongside timings (ESP32: SineEffectModule 84 B, PreviewModule 84 B, ProducerLayer 32 B, ConsumerLayer 56 B). ESP32 flash +1 020 B, RAM +160 B; health check buffer (~64 B/module) noted in [Parking Lot](iterations.md#parking-lot). Phase details: [Build and Runtime Results](modules/build-and-runtime.md).

---

## Iteration 8 — Phased Plan (ModuleManager, JSON UI, and Key/Value)

Iteration 7 established the Layer architecture and runtime introspection. Iteration 8 implements configuration management, the user-facing UI, and inter-module communication beyond layers.

### Phase 7 — ModuleManager and persistent configuration ✅

**Goal:** remove the hardcoded module list from `main.cpp`.

- `ModuleManager` module: reads a JSON config from the filesystem (LittleFS on ESP32, local path on PC), instantiates modules by type name, loads their control defaults, wires their Layer references, and calls `scheduler.add()`.
- Type registry: a small factory keyed by module type name, populated at link time (one `static` registration line per module type).
- System vs application module separation — a minimum subset of system modules (just `ModuleManager` itself for now).
- `main.cpp` reduces to: create `Scheduler`, create `ModuleManager`, add it, run.
- Initial JSON config ships `SineEffectModule` + `ProducerLayer` + `ConsumerLayer` + `PreviewModule`.
- **Per-Module state persistence.** Each Module exposes a JSON state blob; `ModuleManager` loads it before `setup()` and writes it back on teardown. No pub/sub yet — write-on-teardown only; live mutation API comes in a later phase.
- doctest: TypeRegistry create/unknown-type; `setProps` correctness; `loadState`/`saveState` round-trip; ModuleManager loads config and wires pipeline.
- Architecture: [architecture.md — Module kinds and the ModuleManager](architecture.md#module-kinds-and-the-modulemanager). Design: [design.md — Module Controls and Data Flow](design.md#module-controls-and-data-flow).

**Done when:** editing the JSON config to remove `SineEffectModule` removes it from the running system on the next start ✅ (verified).

**Results:** 7 new doctest cases (25 total, 111 assertions, all passing — [build-logs/run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log)). PC: modules loaded from `modules.json`, tick rate ~175 K fps, state persisted to `state/sine1.json` and `state/preview1.json` ([build-logs/run-pc.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-pc.log)). ESP32: modules loaded from LittleFS, tick rate ~248 fps, RAM 34.2 KB (9.7%), Flash 200 KB (15.3%), FS 12 KB (0.9%) ([build-logs/run-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-esp32.log), [build-logs/build-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/build-esp32.log)).

**Note:** live control mutation (through the ModuleManager API) requires the pub/sub + debounce path and is addressed in Iteration 10 phase 10. What is in place here is load-on-startup / save-on-teardown — enough to prove the persistence plumbing works.

---

## Questions and Suggestions 9

*These questions drove the design decisions for Iteration 10 (phases 8–12). Each answer has been folded into the relevant documents; this list is now a reference map.*

1. **HTTP server library** — ESP32: ESPAsyncWebServer confirmed (callback-based, proven in the MoonLight ecosystem). PC/rPi: cpp-httplib chosen over Crow — single-header, no build dependencies, WebSocket built-in since v0.14, and the closest callback style to ESPAsyncWebServer. → *[Implementation: HTTP Server and WebSocket](implementation.md#http-server-and-websocket)*

2. **addControl pattern from MoonLight** — projectMM adopts MoonLight's direct-pointer binding model: `addControl(variable, name, type, min, max)` stores the variable's address alongside the schema descriptor; `setControl` writes through that pointer without JSON overhead per tick; `onUpdate(key)` is a virtual hook for modules that must react to a change. → *[Design: Control Declaration and Direct-pointer Access](design.md#control-declaration-and-direct-pointer-access)*

3. **setControl and debounce placement** — `setControl` and `addControl` live on `StatefulModule` (per-module binding). The debounce timer for write coalescing lives in `ModuleManager` — it is the orchestrating layer that owns all filesystem interaction, and modules should remain unaware of flush timing. → *[Design: Control Declaration and Direct-pointer Access](design.md#control-declaration-and-direct-pointer-access), [Architecture: State Persistence](architecture.md#state-persistence)*

4. **Frontend serving — embedded vs filesystem** — Frontend HTML/CSS/JS is compiled into the binary on all platforms via a build-step generated header (`frontend_bundle.h`). ESP32 uses PROGMEM, PC/rPi use a string literal. The approach matches established MoonLight practice, keeps the binary self-contained, and eliminates filesystem path dependencies at runtime. → *[Implementation: Frontend Serving](implementation.md#frontend-serving)*

5. **Pixel data transport** — Binary WebSocket frames with a 5-byte header (frame type, width, height) followed by raw RGB bytes. Scales from 16×16 (773 B) to 128×128 (49 157 B) and beyond without a protocol change. Maps directly to a JS `Uint8Array` → `gl.texImage2D` call with no intermediate parsing. → *[Architecture: Pixel Data Transport](architecture.md#pixel-data-transport)*

---

## Iteration 10 — Control Schema and Key/Value Store (Phases 8–9)

Iteration 8 sketched phases 8 and 9 as two coarse units covering the control schema, KV store, and a second effect module. Q&S 9 surfaced the remaining design decisions (HTTP library, addControl pattern, frontend serving, binary pixel transport) and revealed that the full UI story warranted its own iteration. Phases 8 and 9 are the stable foundation; phases 10–12 follow in Iteration 11.

### Phase 8 — Control schema declaration and key/value store ✅

**Goal:** two foundational data structures with no networking — pure C++ additions that the remaining phases build on.

- **addControl pattern on `StatefulModule`:** `addControl(variable, name, type, min, max)` stores the variable's address and schema descriptor. `setControl(key, value)` writes through the stored pointer. `virtual onUpdate(const char* key)` is a no-op hook for modules that need to react. See [design.md — Control Declaration and Direct-pointer Access](design.md#control-declaration-and-direct-pointer-access).
- **JSON schema generation:** `getSchema(JsonObject)` iterates the registered control descriptors and populates a schema JSON object (`id`, `name`, controls array with type/min/max/default). Versioned (`"schema": "0.1"`). `SineEffectModule` and `PreviewModule` adopt `addControl` and expose their controls via `getSchema`.
- **Key/value store:** fixed-capacity table in `src/core/` with typed slots (`float`, `uint8_t`, `bool`). Capacity compile-time constant; no heap allocations after `setup()`. API: `kvSet<T>(key, value)`, `kvGet<T>(key, T default)`, `kvExists(key)`. Keys hashed for fast lookup without `strcmp` on every access. Thread/core reads are lock-free; writes acquire a lightweight spinlock.
- doctest: schema round-trip for SineEffectModule and PreviewModule; `addControl` / `setControl` writes through to the class field; KV get/set for each type; unknown key returns default; table-full condition; zero-residue after teardown.
- Doc pages: update SineEffectModule and PreviewModule pages; add `docs/modules/key-value.md`.

**Done when:** schema JSON is generated correctly for existing modules, `setControl` updates live fields, and the KV table passes its doctest suite — all without a running HTTP server.

**Results:** 26 new doctest cases (51 total, 172 assertions, all passing — [build-logs/run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log)). `addControl` / `setControl` / `getSchema` added to `StatefulModule`; `SineEffectModule` exposes `frequency` and `amplitude` sliders; `PreviewModule` exposes `logEveryN`. `KvStore` singleton added to `src/core/`; all type round-trips, default-return, table-full, and zero-residue conditions verified. Doc page: [docs/modules/key-value.md](modules/key-value.md). ESP32: tick rate ~282 fps (SineEffectModule), RAM 35.3 KB (10.0%), Flash 202 KB (15.5%) ([build-logs/run-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-esp32.log), [build-logs/build-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/build-esp32.log)). **Note:** `sizeof` per module grew from ~84 B to ~312 B due to the embedded `controls_[8]` array (8 × `ControlDescriptor` ≈ 224 B). At 4 modules this is ~900 B extra static RAM — acceptable now, worth revisiting if module count grows significantly.

### Phase 9 — Second effect Module using the key/value store ✅

**Goal:** prove inter-module KV communication with two concurrent effects blending into a single ConsumerLayer — no UI required.

- A second effect Module (**BrightnessModModule**) reads a `float` brightness scalar from the KV store each `loop()` and applies it to a sine wave written into a second `ProducerLayer`.
- `SineEffectModule` publishes the scalar to the KV store each tick, demonstrating producer/consumer independence.
- Both ProducerLayers blend into `ConsumerLayer`; `PreviewModule` logs the combined checksum.
- `REGISTER_MODULE(BrightnessModModule)` in `ModuleRegistrations.cpp`; wired in `modules.json`.
- `ConsumerLayer.setInput` updated to accept any key with prefix `"source"` (e.g. `"source2"`) enabling multi-producer wiring via `modules.json` object keys.
- doctest: two modules share a KV value; changing the value changes the blended output; zero-residue on teardown.
- Doc page for `BrightnessModModule`.

**Done when:** the walking skeleton runs with two effects and the KV handoff is verified in CI — no HTTP server needed.

**Results:** 8 new doctest cases (59 total, 199 assertions, all passing — [build-logs/run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log)). `BrightnessModModule` added to `src/modules/`; `ConsumerLayer.setInput` accepts `"source"`, `"source2"`, … keys; `SineEffectModule` publishes `amplitude` as KvStore `"brightness"` each tick. KvStore pipeline confirmed live: `HEALTH module=BrightnessModModule tick=1 brightness=1.00`. Doc page: [docs/modules/brightness-mod-module.md](modules/brightness-mod-module.md). ESP32: tick rate ~146 fps (two sine effects), RAM 35.4 KB (10.0%), Flash 204 KB (15.6%) ([build-logs/run-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-esp32.log)). **Note:** two concurrent sine calculations halve the tick rate vs phase 8 (~305 fps → ~146 fps); detailed timings and sizeof comparison in [build-and-runtime.md](modules/build-and-runtime.md#phase-9--brightnessmodmodule--multi-producer-6-modules-1-000-ticks).

---

## Questions and Suggestions 11

*These questions drove the design decisions for Iteration 11 (phases 10–12). Each answer has been folded into the relevant documents; this list is now a reference map.*

1. **Frontend technology** — Plain HTML/CSS/JS confirmed for Phase 10. Smallest possible flash footprint; no build toolchain dependency; zero DOM framework overhead. Svelte 5 and CDN library alternatives are parked for evaluation in a future cycle with flash cost measurements. → *[design.md — Frontend Approach](design.md#frontend-approach)*, *[Deferred — Alternative frontend technologies](#deferred-to-later-iterations)*

2. **Navigation structure** — Flat list of modules for Phase 10. All modules rendered sequentially; no routing, no tab bar. A richer navigation structure (menu per category, collapsible sections) is deferred until module counts make the flat list impractical. → *[implementation.md — Frontend Serving](implementation.md#frontend-serving)*, *[Deferred — Navigation structure beyond flat list](#deferred-to-later-iterations)*

3. **Schema `category` field** — A `"category"` string is added to the module schema in Phase 10. Categories follow the MoonLight taxonomy: `"effect"`, `"modifier"`, `"layout"`, `"driver"`, `"system"`. The flat-list frontend uses it as a visible label; future navigation structures use it for grouping. Adding the field now is a cheap non-breaking addition; retrofitting it after the schema is in production use would be a breaking change. → *[design.md — Schema v0.1](design.md#schema-v01-walking-skeleton)*

4. **Other schema changes before Phase 10** — No other field names or structures are expected to change before the first browser client lands. The `"0.1"` version is retained; a bump to `"0.2"` is the signal if any field is renamed or removed.

5. **Live control values on page load** — Phase 10 shows the last-saved value from `state/<id>.json`, not the live running value. `GET /api/modules` populates the sliders from the schema `value` field, which reflects what was persisted on last `teardown()`. Showing the truly live in-memory value requires the WebSocket push path added in Phase 11. → *[Deferred — Live control values on page load](#deferred-to-later-iterations)*

6. **Multi-browser conflict handling** — Deferred to Phase 11. Phase 10 is last-write-wins; when two browsers POST conflicting values the later one wins with no feedback to the first. Phase 11's WebSocket push resolves this by broadcasting every state change to all connected clients.

7. **Source maps in the frontend bundle** — Source maps embed the original JS source into the bundle and allow browser DevTools to show readable stack traces and breakpoints. They are not included in Phase 10 (unfamiliar territory; they add bundle size). They will be considered when debugging the frontend becomes a recurring friction point — at that point a `DEBUG_FRONTEND` CMake option that enables them is the natural approach. → *[Deferred — CMake auto-rebuild and source maps](#deferred-to-later-iterations)*

8. **CMake auto-rebuild of the frontend** — Acceptable to trigger manually (`cmake --build`) for Phase 10. Wiring the bundle generator as a CMake `DEPENDS` target (so any change to `src/frontend/` triggers a rebuild) is a useful quality-of-life improvement and will be added when the frontend is edited frequently enough to make manual rebuilds a pain. → *[Deferred — CMake auto-rebuild and source maps](#deferred-to-later-iterations)*

9. **Svelte build pipeline** — Parked with the Svelte alternative. If Svelte is adopted in a future cycle, CMake triggering `npm run build` automatically is the goal; a manual pre-step is acceptable during the initial evaluation. → *[Deferred — Alternative frontend technologies](#deferred-to-later-iterations)*

---

## Iteration 11 — HTTP Server, Plain HTML Frontend, WebSocket, and Footprint CI (Phases 10–12)

Q&S 11 settled the frontend technology (plain HTML/CSS/JS), navigation model (flat list), and schema additions (`category` field) needed before the first browser client can be built. Phases 10–12 deliver the first visible UI, live WebSocket state push, and automated footprint reporting in CI — each a stable checkpoint that does not depend on the next.

### Phase 10 — HTTP server, embedded plain HTML frontend, and live control mutation ✅

**Goal:** the first human-visible interaction — open a URL, see module controls, change a slider, have it persist.

- **HTTP server bootstrap:** ESPAsyncWebServer on ESP32; cpp-httplib on PC/rPi. Both added as library dependencies; server started in `main.cpp` / `setup()` after the Scheduler. See [implementation.md — HTTP Server and WebSocket](implementation.md#http-server-and-websocket).
- **Embedded frontend:** plain HTML/CSS/JS — no framework, no build toolchain dependency. Build step generates `src/frontend/frontend_bundle.h` from `src/frontend/index.html`, `app.js`, `style.css`. HTTP handler serves the bundle from memory on `GET /`. See [implementation.md — Frontend Serving](implementation.md#frontend-serving).
- **REST endpoints:** `GET /api/modules` returns the schema array (one entry per active module, from `getSchema`). `POST /api/modules/{id}/controls/{key}` body `{"value": ...}` calls `setControl`, triggers debounce, and returns updated state.
- **Debounce + write coalescing:** ModuleManager tracks a dirty flag and a timer per module; filesystem flush fires after a short idle window (e.g. 500 ms). Slider drags produce one FS write, not one per tick. See [design.md — Control Declaration and Direct-pointer Access](design.md#control-declaration-and-direct-pointer-access).
- **Schema `category` field:** `getSchema` adds a `"category"` string to each module's JSON — one of `"effect"`, `"modifier"`, `"layout"`, `"driver"`, `"system"`. Used as a visible label in the flat-list UI and as the grouping key for future navigation. See [design.md — Schema v0.1](design.md#schema-v01-walking-skeleton).
- **Frontend layout:** flat list — all modules rendered sequentially, one card per module, showing its name, category, and controls. No routing, no tab bar.
- **Slider initial values:** sliders are populated from the schema `value` field returned by `GET /api/modules` (the last-saved value from `state/<id>.json`). Live in-memory values are not reflected until Phase 11 adds WebSocket push.
- doctest: schema serialization round-trips including `category` field; `setControl` update propagates to running module and survives a restart.

**Done when:** opening the served URL shows SineEffectModule and BrightnessModModule each with their controls and category label; moving a slider mutates the live output and the value persists across a restart.

**Results:** 
| Tests (new / total) | PC tick fps | ESP32 tick fps | ESP32 RAM (static) | ESP32 RAM (runtime) | ESP32 Flash | Module sizeof (ESP32) |
|---|---|---|---|---|---|---|
| 11 / 70 | ~282 K | ~134 | 36 716 B (11.2%) | 98.3 KB / 315 KB (31.2%) | 651 313 B (49.7%) | 1 736 B |

Flash jumped +447 KB from phase 9 (203 973 B → 651 313 B). Component breakdown: WiFi stack + LwIP (~250 KB), ESPAsyncWebServer (~120 KB), AsyncTCP (~60 KB), embedded HTML bundle + HTTP routing code (~17 KB). PC and ESP32 tick rates are unchanged from phase 9 — the HTTP server runs on a separate thread/task and does not touch the scheduler hot path. See [build-and-runtime.md — Phase 10](modules/build-and-runtime.md#phase-10--http-server-embedded-frontend-and-live-control-mutation).

### Phase 11 — WebSocket live state push and WebGL pixel previewer ✅

**Goal:** the frontend becomes live — state updates push to the browser without polling, and the pixel output renders in WebGL.

- **WebSocket endpoint** on the same server (`/ws`). On connect, the server sends the current full state of all modules. On each scheduler tick (debounced to ~20 ms) the server pushes a state update JSON: per-module timings (`min`, `max`, `avg` ms) and current control values.
- **Pub/sub wiring:** ModuleManager registers a callback with the Scheduler tick; the callback serialises state and broadcasts over WebSocket. Modules remain unaware of the WebSocket — they only expose `getSchema` and their control fields.
- **Binary pixel frame:** ConsumerLayer exposes a snapshot method. After each tick the server sends a binary WebSocket frame: 5-byte header (frame type `0x01`, width uint16-LE, height uint16-LE) followed by raw RGB bytes row-major. See [architecture.md — Pixel Data Transport](architecture.md#pixel-data-transport).
- **Frontend WebGL canvas:** JS allocates a `Uint8Array`, receives binary frames, uploads via `gl.texImage2D`, and renders a textured quad. Scales from 16×16 to 128×128 and beyond without JS changes.
- **Frontend timing display:** state update JSON drives a per-module timing panel alongside the controls.
- doctest: WebSocket state JSON structure; binary frame header correctness; pixel data matches ConsumerLayer checksum.

**Done when:** the browser shows the sine wave rendering live in a WebGL canvas alongside timing figures, updating at ~50 Hz without polling.

**Results:** Phase 11 complete. 15 new tests / 85 total (284 assertions). PC tick rate ~304 K fps (unchanged from phase 10 — WsServer runs on background threads, hot path untouched). ESP32 tick rate ~145 fps at 1 000 ticks, stabilising at ~126–133 fps under WiFi + WebSocket broadcast load. Static RAM 36 984 B (11.3%), Flash 677 325 B (51.7%) — delta from phase 10: +268 B RAM, +26 012 B Flash. Flash delta breakdown: WsServer code ~13 KB (SHA1 + base64 + raw TCP on PC; AsyncWebSocket framing on ESP32), frontend WebGL canvas + WebSocket JS ~13 KB. Runtime RAM 98.7 KB / 314.7 KB (31.4%), FS 20.0 KB / 1.4 MB (1.4%). Module sizeof total 1 736 B (unchanged). Live browser control confirmed: WebSocket state updates pushed to browser; slider changes (`frequency=3.425`, `logEveryN=395`) persisted in state files mid-run. See [build-and-runtime.md — Phase 11](modules/build-and-runtime.md#phase-11--websocket-live-state-push-and-webgl-pixel-previewer).

### Phase 12 — Automated footprint CI report

**Goal:** every PR reports the ESP32 flash and heap delta versus `main` so regressions are visible before they land.

- GitHub Actions step builds the `esp32dev` target and extracts flash (`.text` + `.rodata` + `.data`) and heap (`.bss` + `.data`) from the ELF/map file.
- Delta is computed against the last `main` build (cached artifact between runs).
- Result posted as a PR check annotation — green if within budget, yellow if within 5%, red if over.
- Budget baseline established from the phase 12 `main` build; thresholds documented in [Standards and Guidelines](standards-and-guidelines.md).
- No new source code changes beyond the CI workflow file and a small helper script.

**Done when:** a test PR against `main` shows the footprint annotation with correct delta figures.

**Results:** ✅ Phase 12 complete. No source code changes — CI workflow and tooling only. `scripts/esp32_footprint.py` parses `RAM:` / `Flash:` lines from `build-logs/build-esp32.log`, loads a baseline JSON from the GitHub Actions cache, and writes a Markdown footprint table to `$GITHUB_STEP_SUMMARY`. Budget caps: Flash ≤ 1 048 576 B (1 MiB), static RAM ≤ 65 536 B (64 KiB); yellow zone > 90% of cap. The cache key uses `github.run_id` so a fresh entry is always written; `restore-keys` falls back to the latest prefix so PRs compare against the most recent `main` build. See [standards-and-guidelines.md — Footprint Budgeting](standards-and-guidelines.md#footprint-budgeting).

---

## Deferred to later iterations

- FastLED integration and a real LED driver Module.
- rPi and Linux/Windows PC builds added to CI.
- 3D layouts and effects.
- Richer module manifest (tags, capabilities, platform constraints).
- **Runtime add/remove** of modules from the UI (phase 7 only handles startup-time config).
- **Workflow / prerequisite hints** — pointing the user at modules they need to configure before others can run.
- **Consolidating ModuleManager and Scheduler**, or letting one implement the other. Revisit when we have experience with both.
- **Layer hierarchy** — layers containing other modules.
- **Alternative frontend technologies** — Svelte 5 (compiled, reactive, rich component ecosystem including folder trees and node-graph views; requires Node.js in build pipeline) and CDN-hosted widget libraries (e.g. jqWidgets, Alpine.js; require client internet access, not suitable for standalone ESP32 operation). Evaluate with flash cost measurements when the plain HTML frontend becomes a scaling bottleneck. → *Q&S 11.1*
- **Navigation structure beyond flat list** — a menu or tab bar grouping modules by `category`, collapsible sections, or a sidebar. Pick up when the module count makes the flat list unwieldy (rule of thumb: >10 active modules on a single page). → *Q&S 11.2*
- **Live control values on page load** — `GET /api/modules` currently returns the last-saved value from `state/<id>.json`. Returning the truly live in-memory field value requires either a synchronous read from the scheduler hot path (lock concerns) or routing through the WebSocket push path added in Phase 11. Defer to Phase 11. → *Q&S 11.5*
- **CMake auto-rebuild of the frontend** — wire the `frontend_bundle.h` generator as a CMake `DEPENDS` target so any change to `src/frontend/` triggers a rebuild without a manual step. Low priority while the frontend is small; add when frontend edits are frequent. → *Q&S 11.8*
- **Frontend source maps** — embed the original JS source in the bundle via a `DEBUG_FRONTEND` CMake option to enable readable DevTools stack traces and breakpoints. Add when debugging the frontend becomes recurring friction. → *Q&S 11.7*
- Anything on the [Parking Lot](#parking-lot) that is not explicitly pulled into an iteration.