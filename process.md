# projectMM — Process Document

> **Working name:** projectMM (MM = MoonModules). This is a temporary name and may change before the first release.

## Style

This document uses **we** throughout (not "I"). projectMM is intended as a community project from day one, and the voice should reflect that. Personal anecdotes and single-maintainer history belong in the Background section, framed as *learnings*, not as authorship.

---

## Why We Are Building This

projectMM is a deliberate restart from scratch. We are not forking an existing codebase or extending one — we are re-deriving the system from first principles. The reasons:

- **AI changes the ball game.** Code that used to be expensive to write is now cheap. Systems designed under the old cost model made trade-offs (monolithic modules, dense abstractions, implicit conventions) that no longer make sense. A codebase designed to be *read and extended by AI agents* looks different from one designed to minimize keystrokes for a human maintainer.
- **Technical debt compounds.** Every system we have shipped or contributed to eventually hit a wall where the cost of adding features exceeded the value delivered. Rather than paying that tax again on an inherited codebase, we want to start clean with explicit anti-debt practices baked into the process.
- **Contribution friction is real.** Past projects have been effectively single-maintainer despite being open source. We want to design the system — its code, its documentation, its module boundaries — so that a new contributor (human or AI) can make a meaningful change on day one.
- **Cross-platform from the start.** Previous projects started MCU-first and bolted on desktop support later, which never felt native. projectMM treats PC, Raspberry Pi, and ESP32 as peer targets from commit #1.
- **A generic runtime beats a domain-specific one.** LED animation is our entry domain, but the same runtime shape (modules with a setup/loop lifecycle, a hot path, JSON-driven UI) fits audio processing, sensor pipelines, and other repeating-process domains. Designing generically costs little extra now and buys optionality later.

---

## Background

The people starting projectMM maintain two existing repositories under [MoonModules](https://github.com/MoonModules):

- **[WLED-MM](https://github.com/MoonModules/WLED-MM)** — a fork of WLED, used as a playground for new functionality that could not (or should not) land upstream.
- **[MoonLight](https://github.com/MoonModules/MoonLight)** — a from-scratch project built after WLED-MM hit architectural limits. MoonLight introduced the *Node* concept (see [MoonLight nodes](https://moonmodules.org/MoonLight/develop/nodes/)) and is a fork of [ESP32-sveltekit](https://github.com/theelims/ESP32-sveltekit) for its UI system. See also [why MoonLight exists](https://moonmodules.org/MoonLight/moonlight/overview/#why-build-moonlight-when-wled-already-exists).

### What We Keep

- The **setup/loop lifecycle** per module, directly inspired by Arduino's `setup()` / `loop()` — it is simple, everyone understands it, and it maps cleanly to both MCU and desktop runtimes.
- The **modular functionality** idea, originally from WLED usermods, then refined into MoonLight Nodes.
- The idea of a **JSON-defined UI per module**, where the backend describes its controls and the frontend renders them.
- **Clean teardown:** a module that is removed cleans up everything it created.

### What We Leave Behind

- **Dependency on an upstream UI framework we do not control.** MoonLight's dependency on ESP32-sveltekit tied its flash/heap budget to decisions made elsewhere and made classic ESP32 devices painful.
- **Implicit conventions and undocumented design decisions.** MoonLight has strong opinions that live in one maintainer's head, which is a known barrier to contribution.
- **Monolithic frontend builds** that consume a large share of an ESP32's flash before the application gets its first byte.
- **"Nodes and noodles" as a user-facing metaphor.** The runtime concept is valuable, but the graphical-noodles presentation was never delivered and the name constrains the mental model. We will use a more generic term (see Design).

### Domain Presence

[moonmodules.org](https://moonmodules.org) is the group's home. [moonmodules.org/MoonLight/](https://moonmodules.org/MoonLight/) is currently the most maintained entry point. We may host projectMM at `moonmodules.org/projectMM` initially and rename later.

---

## Vision

Build a cross-platform, open-source runtime for **modular, loop-driven processes** — small units of work with a setup/loop lifecycle that the runtime schedules as fast as possible. The first domain is LED animation and driving; the runtime is designed so that audio processing, sensor pipelines, and other repeating-process domains fit the same shape.

---

## Core Principles

- **Understandable by humans and AI.** Code is written to be read and extended, not just executed. If an AI agent struggles to contribute, a human probably will too.
- **Minimal footprint.** The base system runs well on the smallest classic ESP32. If a feature forces us above that budget, it is opt-in.
- **Anti-debt by construction.** We treat avoiding technical debt as a first-class design goal, not a cleanup task. See the Standards and Guidelines document.
- **Cross-platform from commit #1.** PC, Raspberry Pi, and ESP32 are peer targets.
- **Open community contributions.** The project is designed to lower the barrier to a first meaningful contribution.
- **Iterative development.** Requirements and design evolve cycle by cycle, driven by questions and discoveries from the previous iteration.
- **Generic runtime, specialized modules.** The runtime does not know about LEDs. LED support is a set of modules, alongside (future) audio, sensor, and other modules.

---

## The System in One Paragraph

projectMM is a **module runtime**. A Module is a unit of work with a `setup()` phase (allocate, register UI, subscribe to inputs) and a `loop()` phase (do work, repeatedly, as fast as the runtime allows). Modules register themselves with a scheduler that runs their loops on a hot path. Each Module also publishes a JSON description of its controls, which any frontend can render into a UI. Modules can be added and removed at runtime; removal cleans up everything the Module created. The same runtime binary shape runs on ESP32, Raspberry Pi, and PC, with platform-specific modules providing I/O (GPIO, audio devices, network sockets, LED drivers, etc.).

---

## Architecture (Summary)

Full details live in [architecture.md](architecture.md). Summary:

- **Module runtime (core):** small, portable C/C++ core that schedules Module loops and owns the hot path.
- **Module API:** `setup()`, `loop()`, `teardown()`, plus a UI description hook and a control/state hook.
- **Hot path:** the sequence that runs every tick — all active Module loops, followed by the I/O drivers that consume their output (e.g. pushing pixels to LED strips). The hot path is measured and budgeted.
- **Frontend:** HTML/CSS/JS that reads each Module's JSON UI description and renders controls. Served by the runtime on MCU and desktop alike.
- **Platform abstraction:** a thin layer so that the same Module compiles on ESP32, rPi, and PC wherever it makes sense.
- **Control interfaces:** REST and MQTT endpoints for external tools.
- **Inter-instance sync:** multiple projectMM instances can discover each other and synchronize at several levels (passive mirror, active control, shared processing). This is an architectural placeholder — see parking lot.

---

## Design (Summary)

Full details live in [design.md](design.md). Key decisions captured so far:

- **Lifecycle:** Arduino-style `setup()` / `loop()` per Module, plus explicit `teardown()`.
- **UI description:** each Module emits JSON describing its controls (type, range, label, grouping). The frontend is a JSON interpreter, not a hand-coded form per Module.
- **Naming of the unit:** we use **Module** in this document. "Node" and "Process" are alternatives under discussion — see Questions and Suggestions 2.
- **Frontend approach:** start with pure HTML/CSS/JS driven by the JSON description, no heavyweight framework. Reactivity is added only if measurement shows it is needed. See design.md for rationale and the Svelte comparison.
- **Language:** C/C++ for the backend; HTML/CSS/JS for the frontend.

---

## Implementation (Summary)

Full details live in [implementation.md](implementation.md). Scope covered there:

- Build system and cross-compilation strategy (PC / rPi / ESP32).
- ESP-IDF vs Arduino framework decision (open).
- Test and simulation tooling (Wokwi, WASM, native tests on PC).
- CI/CD pipeline across platforms, including deployment to real hardware where practical.
- Installer / updater story.
- Candidate third-party libraries (FastLED, ArduinoJson, ESPAsyncWebServer, and alternatives).
- Documentation toolchain (MkDocs as the current choice).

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
- **Version control.** GitHub is the primary host. The repository is [ewowi/projectL](https://github.com/ewowi/projectL) (will be moved/renamed to projectMM under MoonModules when appropriate).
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

---

## Questions and Suggestions 1

*These questions drove this iteration. Each answer has been folded into the sections above; this list is now a reference map.*

1. **Project name** — Renamed to **projectMM** (MoonModules); temporary. → *Background, Parking Lot*
2. **Unit of modularity** — Dropped "nodes and noodles" as a name. The unit is a modular piece of functionality with a setup/loop lifecycle, generic enough to cover LED effects, audio processing, sensor pipelines, and other repeating processes. Currently called **Module**. → *The System in One Paragraph, Architecture, Design*
3. **Hot path** — Defined as running all active Module loops and driving their output (e.g. LEDs) as fast as possible. → *Architecture*
4. **Platform priority** — ESP32 for historical reasons, but slow to iterate on due to flashing; PC is strongly desirable for fast iteration; rPi is a middle-ground candidate when ESP32 CPU is insufficient. All three are peer targets. → *Core Principles, Architecture*
5. **Frontend framework** — Preference for no framework: HTML/CSS/JS driven by JSON metadata from each Module. Reactivity (à la Svelte) only if proven necessary. → *Design*
6. **Backend language** — C/C++ confirmed, with openness to alternatives. → *Design*
7. **Documentation tool** — MkDocs confirmed, open to alternatives. → *Implementation*
8. **License** — GPL-3.0 for now, open to alternatives. → *Already applied to the repository*
9. **Contribution model** — Open community contributions from the start. Explicit goal: lower the barrier for new contributors (human and AI). → *Core Principles, Standards and Guidelines*
10. **AI agents scope** — Code generation (Claude Code), PR review (CodeRabbit), tool-agnostic. → *Development Process*

**Additional items raised in this cycle** (folded in or parked):

- Test and simulation tooling (Wokwi, WASM, native tests) → *Implementation*
- Candidate libraries (FastLED, ArduinoJson, ESPAsyncWebServer) → *Implementation*
- ESP-IDF vs Arduino framework → *Implementation, Parking Lot*
- Installer → *Parking Lot*
- REST/MQTT endpoints → *Parking Lot*
- Supersync (multi-instance synchronization) → *Parking Lot*
- Why we are starting from scratch → *Why We Are Building This*
- Avoiding technical debt → *Core Principles*
- MCU flash/heap constraints → *Core Principles, Design*

---

## Questions and Suggestions 2

*Open questions for the next iteration.*

### Naming and scope
1. **Module vs alternative term.** Is "Module" the right name for the unit of work? Alternatives: *Process* (clashes with OS processes), *Task* (clashes with FreeRTOS tasks), *Node* (previous MoonLight term), *Block*, *Unit*. Or do we want a domain-neutral invented term?
2. **Entry domain framing.** How explicitly should LED animation be called out as the entry domain in the vision, versus kept deliberately generic? The risk of generic framing is that nobody knows what the project *does*; the risk of LED framing is that audio/sensor contributors feel excluded.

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
12. **Repository move.** Do we move the repository from `ewowi/projectL` to `MoonModules/projectMM` now, or wait until the name is final?

### Implementation
13. **Primary dev platform for iteration 1.** Given the preference for fast iteration, should iteration 1 target the PC build first and bring ESP32 online in iteration 2 or 3?
14. **ESP-IDF vs Arduino decision criterion.** What concretely decides this? FastLED compatibility is one factor; are there others (RTOS features, build system, community)?
