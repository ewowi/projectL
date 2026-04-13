# projectMM — Modules

> This section documents each Module: what it does, its controls, and any platform constraints. The module system is described in [architecture.md](../architecture.md); the Module lifecycle in [design.md](../design.md#module-lifecycle).

---

## Phase 1

No Modules yet. The walking skeleton (phase 3) introduces the first two:

- **SineEffectModule** — a 2D sine effect that writes RGB values into its channels array. Controls: `frequency`, `amplitude`.
- **PreviewModule** — reads from the channels array and streams it to the WebGL previewer in the served frontend. Controls: `zoom`.

---

## Adding a Module

Every Module requires, before it can be merged:

1. A doc page in this directory (`docs/modules/<name>.md`).
2. Non-trivial doctest cases covering its real behavior.
3. A JSON UI schema (`id`, `name`, control definitions).
4. A footprint report showing it fits within the ESP32 classic budget.

See [Standards and Guidelines](../standards-and-guidelines.md#definition-of-done-for-a-module) for the full checklist.
