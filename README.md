# projectMM

> **Working name:** projectMM (MM = MoonModules). Temporary name — may change before first release.

A cross-platform, open-source runtime for **modular, loop-driven processes**. Small units of work (`Modules`) with a `setup()`/`loop()` lifecycle, scheduled as fast as possible across ESP32, Raspberry Pi, and PC.

The entry domain is LED animation. The runtime is shaped to fit audio processing, sensor pipelines, and other repeating-process domains without modification.

**Docs:** [moonmodules.org/projectMM](https://moonmodules.org/projectMM)

---

## Why

- **AI changes the ball game** — a codebase designed to be read and extended by AI agents looks different from one designed to minimize keystrokes.
- **Technical debt compounds** — start clean with anti-debt practices baked in from day one.
- **Contribution friction is real** — a new contributor (human or AI) should be able to make a meaningful change on day one.
- **Cross-platform from the start** — PC, Raspberry Pi, and ESP32 are peer targets from commit #1.
- **Generic runtime beats domain-specific** — the same runtime shape fits LED animation, audio, sensors, and more.

---

## Documentation

| Document | Contents |
|---|---|
| [docs/process.md](docs/process.md) | Why we are building this, background, vision, principles, development process |
| [docs/architecture.md](docs/architecture.md) | Components, boundaries, and how they fit together |
| [docs/design.md](docs/design.md) | Specific design decisions and their rationale |
| [docs/implementation.md](docs/implementation.md) | Build system, testing, CI/CD, tooling, third-party libraries |

Full rendered docs at [moonmodules.org/projectMM](https://moonmodules.org/projectMM).

---

## Background

Maintained by the [MoonModules](https://github.com/MoonModules) group — contributors to [WLED-MM](https://github.com/MoonModules/WLED-MM) and authors of [MoonLight](https://github.com/MoonModules/MoonLight). projectMM takes the best ideas from both while starting clean.

---

## License

[GPL-3.0](LICENSE)
