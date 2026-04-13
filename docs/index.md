# projectMM

> **Working name:** projectMM (MM = MoonModules). This is a temporary name and may change before the first release.

projectMM is a **cross-platform, open-source runtime for modular, loop-driven processes** — small units of work with a `setup()`/`loop()` lifecycle that the runtime schedules as fast as possible. The first domain is LED animation; the runtime is designed so that audio processing, sensor pipelines, and other repeating-process domains fit the same shape.

---

## Why We Are Building This

projectMM is a deliberate restart from scratch — not a fork, not an extension, but a re-derivation from first principles. The reasons:

- **AI changes the ball game.** Code designed to be read and extended by AI agents looks different from code designed to minimize keystrokes for a human maintainer.
- **Technical debt compounds.** We want to start clean with explicit anti-debt practices baked into the process from day one.
- **Contribution friction is real.** The project is designed so that a new contributor (human or AI) can make a meaningful change on day one.
- **Cross-platform from the start.** PC, Raspberry Pi, and ESP32 are peer targets from commit #1.
- **A generic runtime beats a domain-specific one.** LED animation is our entry domain, but the same runtime shape fits audio, sensors, and other repeating-process domains.

Full context: [Process](process.md)

---

## Vision

Build a cross-platform, open-source runtime for **modular, loop-driven processes** — small units of work with a setup/loop lifecycle that the runtime schedules as fast as possible. The first domain is LED animation and driving; the runtime is designed so that audio processing, sensor pipelines, and other repeating-process domains fit the same shape.

---

## Core Principles

- **Understandable by humans and AI.** Code is written to be read and extended, not just executed.
- **Minimal footprint.** The base system runs well on the smallest classic ESP32.
- **Anti-debt by construction.** Avoiding technical debt is a first-class design goal, not a cleanup task.
- **Cross-platform from commit #1.** PC, Raspberry Pi, and ESP32 are peer targets.
- **Open community contributions.** Designed to lower the barrier to a first meaningful contribution.
- **Iterative development.** Requirements and design evolve cycle by cycle.
- **Generic runtime, specialized modules.** The runtime does not know about LEDs — LED support is a set of modules.

---

## The System in One Paragraph

projectMM is a **module runtime**. A Module is a unit of work with a `setup()` phase (allocate, register UI, subscribe to inputs) and a `loop()` phase (do work, repeatedly, as fast as the runtime allows). Modules register themselves with a scheduler that runs their loops on a hot path. Each Module also publishes a JSON description of its controls, which any frontend can render into a UI. Modules can be added and removed at runtime; removal cleans up everything the Module created. The same runtime binary shape runs on ESP32, Raspberry Pi, and PC, with platform-specific modules providing I/O.

---

## Documentation

| Document | What it covers |
|---|---|
| [Process](process.md) | Why we are building this, background, vision, principles, development process |
| [Architecture](architecture.md) | Components, their boundaries, and how they fit together |
| [Design](design.md) | How and why of specific design decisions |
| [Implementation](implementation.md) | Build system, testing, CI/CD, tooling, and third-party libraries |

---

## Background

The people starting projectMM maintain:

- **[WLED-MM](https://github.com/MoonModules/WLED-MM)** — a fork of WLED, used as a playground for new functionality.
- **[MoonLight](https://github.com/MoonModules/MoonLight)** — a from-scratch project that introduced the *Node* concept and is the direct predecessor of projectMM.

projectMM takes the best ideas from both — the setup/loop lifecycle, modular functionality, JSON-driven UI — while leaving behind the technical debt and single-maintainer dynamics.

---

## License

GPL-3.0. See [LICENSE](https://github.com/MoonModules/projectMM/blob/main/LICENSE).
