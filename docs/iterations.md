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

- **Supersync.** Multi-instance synchronization inspired by drone swarms. Levels: passive mirror, active control, group control, shared processing with synchronized clocks. See [architecture.md](architecture.md#inter-instance-synchronization-supersync).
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

*Open questions for the next iteration.*

### Architecture
1. **Generic shared-data replacement.** What is a clean replacement for MoonLight's ad-hoc SharedData for generic typed values between Modules? Fast, small, hot-path compatible. Is a typed key/value table with fixed-size slots enough, or do we need something richer?
2. **Supersync discovery and clock sync.** At least for the "mirror" and "control" levels: mDNS, MQTT, or explicit config for discovery? What is the cheapest clock-sync scheme that keeps two LED strips visibly in phase?
3. **Walking skeleton data flow.** Pin down exactly what the first effect Module produces, what the first driver Module consumes, and how the double buffer is shaped for that pair. Concrete over abstract.

### Design
4. **JSON schema v0.1.** Freeze the minimum viable schema for the first demo: control types (slider, color, select), state channel, per-Module timing fields. Version the schema from day one.
5. **Module manifest.** How does a Module declare its identity, capabilities, platform constraints, and dependencies to the runtime? One JSON blob, C++ struct, or both?

### Implementation
6. **PC output driver for the first demo.** What does the first PC-native "visualizer" Module look like — terminal, window, WebGL in the served frontend? The cheapest option that lets us see effect output without hardware.
7. **CI matrix for iteration 4.** What is the minimum CI matrix that gives us signal without becoming a maintenance burden: PC (Linux) native tests only, or PC (Linux/macOS/Windows) + one ESP32 build?
8. **Measurement harness.** How do we measure hot-path timings consistently across PC and ESP32 so the numbers are comparable? A shared timing abstraction in the PAL, or separate harnesses per platform?

### Process
9. **Definition of done for a Module.** Tests, doc page, JSON schema, footprint budget — what is the full checklist that turns a draft Module into a merged one? Belongs in [standards-and-guidelines.md](standards-and-guidelines.md).
10. **Footprint budgeting.** How do we track the ESP32 classic flash/heap budget across PRs so we notice a regression before it matters? Automated report in CI, or periodic manual check?
