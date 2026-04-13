# Project L — Kickoff Document

## Overview

This document is the living foundation of Project L. It captures the vision, principles, and process that will guide development from concept to production. The project is built iteratively: each cycle refines the product and this document evolves with it.

---

## Vision

Build a cross-platform, open-source software product with a minimal code footprint, designed to run on everything from a desktop to a microcontroller. The architecture is nodes-and-noodles based, supporting visual process flows with a clearly defined hot path for performance-critical operations.

---

## Core Principles

- **Understandable code** — Written for humans first. Clarity over cleverness.
- **Minimal footprint** — Lean enough to run on constrained devices (ESP32, Raspberry Pi).
- **Open source** — Hosted on GitHub (or equivalent), open to contributions.
- **Iterative development** — Requirements and design evolve cycle by cycle, driven by questions and discoveries from the previous iteration.
- **AI-assisted** — AI agents are first-class participants in development, testing, and documentation.

---

## Architecture

### Platforms
- PC (desktop)
- Raspberry Pi (rPi)
- Microcontrollers (ESP32)

### Application Structure
- **Backend** — Core logic, process flow engine, hot path execution
- **Frontend** — Desktop and mobile UI
- **Nodes and noodles** — Visual, graph-based programming model for defining and connecting process flows

### Key Characteristics
- Hot path: a well-defined, performance-optimized execution path through the system
- External library integration (sourced from GitHub and other open ecosystems)
- Support for process flow definitions at both high and low abstraction levels

---

## Documentation

Each major concern has its own dedicated document, maintained alongside the code:

| Document | Purpose |
|---|---|
| Architecture document | System structure, component boundaries, platform targets |
| Design document | Detailed design decisions, data models, interfaces |
| Implementation document | How to build, run, and extend the system |
| Standards and guidelines | Coding standards, contribution guidelines, review criteria |

Documentation is integrated into the project (e.g. via MkDocs or equivalent) so it stays current and is always discoverable.

---

## Development Process

### Workflow
- **Iterative cycles** — Each cycle begins with a review of the previous cycle's questions and suggestions
- **Ideas flow top-down** — From high-level vision to low-level implementation detail, refined each cycle
- **Version control** — GitHub (primary), with openness to other platforms in the future
- **CI/CD** — Automated pipelines for build, test, and deployment across all target platforms
- **Automated testing** — Unit, integration, and system-level tests; coverage is part of the definition of done

### Tooling
- AI agents integrated into development and review workflows
- MkDocs (or equivalent) for integrated, versioned documentation
- External libraries sourced from GitHub where appropriate

---

## Questions and Suggestions

*These are open questions that will drive the next iteration.*

1. **Project name** — "Project L" is a working title. What is the intended name, and does it have domain significance?
2. **Nodes and noodles** — What is the primary use case for the graph model? Data pipelines, UI composition, process automation, or something else?
3. **Hot path** — What defines the hot path? Is it latency-sensitive I/O, computation, or control flow?
4. **Platform priority** — Which platform is the primary development target for the first iteration: PC, rPi, or ESP32?
5. **Frontend framework** — Any preference for the desktop/mobile UI framework (e.g. Qt, Tauri, Flutter, web-based)?
6. **Backend language** — Any language preference or constraint, particularly given the ESP32 target (C/C++, MicroPython, Rust)?
7. **Documentation tool** — Is MkDocs the confirmed choice, or is this open for evaluation?
8. **Open source license** — MIT, Apache 2.0, GPL, or other?
9. **Contribution model** — Solo project, small team, or open community contributions from the start?
10. **AI agents scope** — Are AI agents used for code generation, testing, documentation, all of the above, or something specific?
