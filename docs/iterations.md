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

A dedicated Standards and Guidelines document will be added in a future iteration. It will cover:

- Coding standards for C/C++ and JS
- Review criteria and the anti-debt checklist
- AI usage rules (see [MoonLight's AI guidelines](https://moonmodules.org/MoonLight/develop/standardsguidelines/#artificial-intelligence) as a starting point)
- Contribution workflow

---

## Development Process

- **Iterative cycles.** Each cycle begins by reviewing the previous cycle's *Questions and Suggestions* section and closes by writing a new one.
  - **Processing a Q&S cycle:** Answers are written directly into the relevant Q&S section of this document. Once complete, prompt with: *"Answers to Questions and Suggestions of iteration X have been added in their section in iterations.md. Please review the answers, move each one to the appropriate document (architecture, design, or implementation) or to the Parking Lot, compact the Q&S section into a reference map with links following the pattern of Questions and Suggestions 1, and add a new Questions and Suggestions section for the next iteration."*
- **Top-down refinement.** Ideas flow from vision → architecture → design → implementation, with each layer free to push back on the one above.
- **Version control.** GitHub is the primary host. The repository is [ewowi/projectMM](https://github.com/ewowi/projectMM) (will be moved/renamed to projectMM under MoonModules when appropriate).
- **CI/CD.** Automated build, test, and (where possible) deploy across PC, rPi, and ESP32.
- **Automated testing.** Unit, integration, and hardware-in-the-loop. Coverage is part of the definition of done.
- **AI in the workflow.** Code generation and review are AI-assisted. We stay tool-agnostic: currently Claude Code for generation and CodeRabbit for PR review, with active experiments on others (e.g. Mistral Devstral).

---

## Parking Lot

Items raised but deferred to a later cycle. They are noted here so they are not lost; most also appear as placeholders in the architecture, design, or implementation documents.

- **Supersync.** Multi-instance synchronization inspired by drone swarms. Levels: passive mirror, active control, group control, shared processing with synchronized clocks. *See [architecture.md](architecture.md).*
- **Installer / updater.** Easy first install and in-place upgrade across platforms. *See [implementation.md](implementation.md).*
- **REST and MQTT endpoints.** External control surface. *See [architecture.md](architecture.md).*
- **Hardware-in-the-loop testing.** Automated deployment to real devices and observation of their output. *See [implementation.md](implementation.md).*
- **ESP-IDF vs Arduino framework.** Affects FastLED compatibility. *See [implementation.md](implementation.md).*
- **Domain / site hosting.** `moonmodules.org/projectMM` as an initial home, with a possible rename later.
- **Final project name.** projectMM is a working title.
- **Repository move.** Transfer from `ewowi/projectMM` to `MoonModules/projectMM`. Deferred until the project name is final and a proof of concept runs on all platforms with CI/CD in place.

---

## Questions and Suggestions 1

*These questions drove iteration 1. Each answer has been folded into the relevant documents; this list is now a reference map.*

1. **Project name** — Renamed to **projectMM** (MoonModules); temporary. → *Parking Lot*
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
- ESP-IDF vs Arduino framework → *[Implementation](implementation.md), Parking Lot*
- Installer → *Parking Lot*
- REST/MQTT endpoints → *Parking Lot*
- Supersync (multi-instance synchronization) → *Parking Lot*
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

*Open questions for the next iteration.*

### Architecture
1. **Platform abstraction layer design.** What is the minimal API surface for the platform abstraction layer? Which primitives does it need to cover (GPIO, timers, filesystem, network, thread/task creation)? How does it handle the ESP-IDF/Arduino axis on ESP32 independently from the ESP32/rPi/PC axis?
2. **Inter-module communication mechanism.** Shared typed buffers, message bus, or pull-based dependency graph? The producer/consumer double-buffer covers pixel data — what covers everything else (control values, sensor readings, events)? Must be fast and small.
3. **State pub/sub implementation.** What is the lightest correct publish/subscribe mechanism for Module state? Candidates: callback list, observer pattern, event queue. Must fit within ESP32 classic flash/heap constraints.
4. **Module ordering and connections.** How do Modules declare execution dependencies? Ordered registration, explicit dependency graph, or implicit ordering by shared buffer ownership?

### Implementation
5. **Hot path budget and measurement.** What is the target tick rate and time budget per Module on each platform? How is it measured, exposed to the frontend, and enforced? What happens when a Module exceeds its budget?
6. **Minimal first-demo scope.** What is the smallest set of Modules for a first runnable demo on PC? Proposed: scheduler + one effect Module + one output driver + web UI serving JSON controls. Does this scope work?
7. **Double-buffer layout.** What does the shared buffer between producers and consumers contain? Fixed-size pixel array, generic typed buffer, or something else? How is buffer size determined — at compile time, startup, or dynamically?

### Process
8. **Standards and Guidelines document.** When do we write it? What is the minimum viable content for iteration 3 versus later: coding standards, anti-debt checklist, AI usage rules, contribution workflow?
