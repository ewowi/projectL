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
- **Top-down refinement.** Ideas flow from vision → architecture → design → implementation, with each layer free to push back on the one above.
- **Version control.** GitHub is the primary host. The repository is [ewowi/projectMM](https://github.com/ewowi/projectMM) (will be moved/renamed to projectMM under MoonModules when appropriate).
- **CI/CD.** Automated build, test, and (where possible) deploy across PC, rPi, and ESP32.
- **Automated testing.** Unit, integration, and hardware-in-the-loop. Coverage is part of the definition of done.
- **AI in the workflow.** Code generation and review are AI-assisted. We stay tool-agnostic: currently Claude Code for generation and CodeRabbit for PR review, with active experiments on others (e.g. Mistral Devstral).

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

*Open questions for the next iteration.*

### Naming and scope
1. **Module vs alternative term.** Is "Module" the right name for the unit of work? Alternatives: *Process* (clashes with OS processes), *Task* (clashes with FreeRTOS tasks), *Node* (previous MoonLight term), *Block*, *Unit*. Or do we want a domain-neutral invented term?
2. **Entry domain framing.** How explicitly should light control (LEDs and other lights via GPIO or network) be called out as the entry domain in the vision, versus kept deliberately generic? The risk of generic framing is that nobody knows what the project *does*; the risk of lighting framing is that audio/sensor contributors feel excluded.

### Runtime and architecture
3. **Single-threaded hot path or multi-threaded?** On PC/rPi a multi-core scheduler is attractive; on classic ESP32 we are effectively single-core for the hot path. Do Modules get any concurrency primitives, or is the contract strictly "one loop at a time"?
4. **Inter-module communication.** How do Modules pass data to each other? Shared buffers? A typed message bus? A pull-based "this module depends on that module's output" graph? This is the core architectural decision and should be made early.
5. **State persistence.** How is Module state (settings, saved presets) stored and restored across restarts? Filesystem layout differs significantly across ESP32, rPi, and PC.
6. **Hot-reload of Modules.** Do we want the ability to load/unload Modules without restarting the runtime? If yes, it constrains memory management significantly on ESP32.

### Frontend
7. **JSON UI description — schema first or code first?** Do we design the JSON schema up front (and validate it) or let it emerge from early Modules and formalize later?
8. **Frontend served from MCU vs separate.** Is the frontend always served by the runtime instance, or can a separate host (e.g. a desktop app) talk to multiple instances over REST/MQTT? This affects Supersync too.
9. **Mobile story.** "Mobile" was mentioned as a frontend target. Does that mean a responsive web UI, or a native app? The former is much cheaper.

### Process and community
10. **What does a "first meaningful contribution" look like?** Concretely: what is the smallest Module a new contributor could add in their first hour? If we can answer this, we can design the onboarding around it.
11. **AI-contributor vs human-contributor balance.** If the code is optimized for AI readability, are there concrete practices that *also* make it more readable for humans, or do we expect divergence?
12. **Repository move.** Do we move the repository from `ewowi/projectMM` to `MoonModules/projectMM` now, or wait until the name is final?

### Implementation
13. **Primary dev platform for iteration 1.** Given the preference for fast iteration, should iteration 1 target the PC build first and bring ESP32 online in iteration 2 or 3?
14. **ESP-IDF vs Arduino decision criterion.** What concretely decides this? FastLED compatibility is one factor; are there others (RTOS features, build system, community)?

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