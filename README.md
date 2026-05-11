# projectMM

> ⚠️ **v1 is frozen — active development is in [projectMM v2](https://github.com/ewowi/projectMM-v2).** This repository is in maintenance-only mode. The restart decision is documented in [Release 9](https://ewowi.github.io/projectMM/development/release-09/). Tag `v1.8.0-pre-restart` marks v1's final pre-restart state.

> **Working name:** projectMM (MM = MoonModules). Temporary name — may change before first release.

A cross-platform, open-source runtime for **modular, loop-driven processes**. Small units of work (`Modules`) with a `setup()`/`loop()`/`teardown()` lifecycle, scheduled as fast as possible across ESP32 (D0, S3, P4 soon), Raspberry Pi (3/4/5), and PC (Windows and MacOS).

The entry domain is light control — LEDs and other light sources, driven directly via GPIO or over a network (Art-NET, DDP, E1.31). The runtime is shaped to fit audio processing, sensor pipelines, and other repeating-process domains without modification.

**Full docs:** [projectMM](https://ewowi.github.io/projectMM)

<figure style="margin:1rem 0; text-align:center">
  <img src="docs/assets/screenshot-v1.4.0.gif" alt="projectMM v1.4.0" style="max-width:300px; width:50%">
  <figcaption>MoonLight running on a browser</figcaption>
</figure>

## Get started

Download the latest nightly build from [GitHub Releases](https://github.com/ewowi/projectMM/releases/tag/nightly) and run it, or flash an ESP32 directly from the same page. On first launch, macOS and Windows will show a security warning for the unsigned binary — see the [Getting Started guide](docs/user-guide/getting-started.md) for how to bypass it and what to do next.

Prefer to build from source? The same guide covers that too.

## Documentation

| Section | What it covers |
|---|---|
| [Why projectMM?](https://ewowi.github.io/projectMM/why-project-mm/) | Motivation, lineage from WLED and MoonLight, and what the clean module abstraction makes possible |
| [User Guide](https://ewowi.github.io/projectMM/user-guide/getting-started/) | Getting started, UI reference, module catalogue, testing, and FAQ |
| [Status](https://ewowi.github.io/projectMM/status/) | Latest deploy summary and unit test results across all build targets |
| [Developer Guide](https://ewowi.github.io/projectMM/developer-guide/architecture/) | Architecture, PAL, adding modules, testing, standards, API reference, and library packaging |
| [Development](https://ewowi.github.io/projectMM/development/index.md) | Sprint history, retrospectives, backlog, and release documents |

---

## Why We Are Building This

projectMM is a deliberate restart from scratch — not a fork, not an extension, but a re-derivation from first principles. The reasons:

- **AI changes the ball game.** Code that used to be expensive to write is now cheap. Systems designed under the old cost model made trade-offs (monolithic modules, dense abstractions, implicit conventions) that no longer make sense. A codebase designed to be *read and extended by AI agents* looks different from one designed to minimize keystrokes for a human maintainer.
- **Technical debt compounds.** Every system we have shipped or contributed to eventually hit a wall where the cost of adding features exceeded the value delivered. Rather than paying that tax again on an inherited codebase, we want to start clean with explicit anti-debt practices baked into the process.
- **Contribution friction is real.** Past projects have been effectively single-maintainer despite being open source. We want to design the system — its code, its documentation, its module boundaries — so that a new contributor (human or AI) can make a meaningful change on day one.
- **Cross-platform from the start.** Previous projects started MCU-first and bolted on desktop support later, which never felt native. projectMM treats PC, Raspberry Pi, and ESP32 as peer targets from commit #1.
- **The runtime shape is domain-agnostic by design.** Light control (LEDs and other lights, via GPIO or network) is our entry domain, but the same module shape (setup/loop/teardown lifecycle, hot path, JSON-driven UI) fits audio processing, sensor pipelines, and other repeating-process domains.

---

## Vision

Build a cross-platform, open-source runtime for **modular, loop-driven processes** — small units of work with a setup/loop/teardown lifecycle that the runtime schedules as fast as possible. The first domain is light control — LEDs and other light sources driven via GPIO or network protocols (Art-NET, DDP, E1.31); the runtime is designed so that audio processing, sensor pipelines, and other repeating-process domains fit the same shape.

---

## Core Principles

- **Understandable by humans and AI.** Code is written to be read and extended, not just executed. If an AI agent struggles to contribute, a human probably will too.
- **Minimal footprint.** The base system runs well on the smallest classic ESP32. If a feature forces us above that budget, it is opt-in.
- **Anti-debt by construction.** We treat avoiding technical debt as a first-class design goal, not a cleanup task.
- **Cross-platform from commit #1.** PC, Raspberry Pi, and ESP32 are peer targets.
- **Open community contributions.** The project is designed to lower the barrier to a first meaningful contribution.
- **Iterative development.** Requirements and design evolve cycle by cycle, driven by questions and discoveries from the previous iteration.
- **Generic runtime, specialized modules.** The runtime does not know about lights. Light support is a set of modules, alongside (future) audio, sensor, and other modules.

---

## The System in One Paragraph

projectMM is a **module runtime**. A Module is a unit of work with a `setup()` phase (allocate, register UI, subscribe to inputs), a `loop()` phase (do work, repeatedly, as fast as the runtime allows) and a `teardown()` phase (closing down). Modules register themselves with a scheduler that runs their loops on a hot path. Each Module also publishes a JSON description of its controls, which any frontend can render into a UI. Modules maintain (persistant) state and can be added and removed at runtime. The same runtime binary shape runs on ESP32, Raspberry Pi, and PC, with platform-specific modules providing I/O (GPIO, audio devices, network sockets, LED drivers, etc.).

---

## Background

The people starting projectMM maintain two existing repositories under [MoonModules](https://github.com/MoonModules):

- **[WLED-MM](https://github.com/MoonModules/WLED-MM)** — a fork of WLED, used as a playground for new functionality that could not (or should not) land upstream.
- **[MoonLight](https://github.com/MoonModules/MoonLight)** — a from-scratch project built after WLED-MM hit architectural limits. MoonLight introduced the *Node* concept (see [MoonLight nodes](https://moonmodules.org/MoonLight/develop/nodes/)) and is a fork of [ESP32-sveltekit](https://github.com/theelims/ESP32-sveltekit) for its UI system. See also [why MoonLight exists](https://moonmodules.org/MoonLight/moonlight/overview/#why-build-moonlight-when-wled-already-exists).

### What We Keep

- The **setup/loop lifecycle** per module, directly inspired by Arduino's `setup()` / `loop()` — it is simple, everyone understands it, and it maps cleanly to both MCU and desktop runtimes.
- The **modular functionality** idea, originally from WLED usermods, then refined into MoonLight Nodes and called Modules here.
- The idea of a **JSON-defined UI per module**, where the backend describes its controls and the frontend renders them.
- **Clean teardown:** a module that is removed cleans up everything it created.

### What We Leave Behind

- **Dependency on an upstream UI framework we do not control.** MoonLight's dependency on ESP32-sveltekit tied its flash/heap budget to decisions made elsewhere and made classic ESP32 devices painful.
- **Implicit conventions and undocumented design decisions.** MoonLight has strong opinions that live in one maintainer's head, which is a known barrier to contribution.
- **Monolithic frontend and backend builds** that consume a large share of an ESP32's flash and memory before the application gets its first byte.
- **"Nodes and noodles" as a user-facing metaphor.** The runtime concept is valuable, but the graphical-noodles presentation was never delivered and the name constrains the mental model. We use the more generic term Module.

---

## License

[GPL-3.0](https://github.com/ewowi/projectMM/blob/main/LICENSE)
