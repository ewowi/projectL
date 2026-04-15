# projectMM — Modules

> This section documents each Module: what it does, its controls, and any platform constraints. The module system is described in [architecture.md](../architecture.md); the Module lifecycle in [design.md](../design.md#module-lifecycle).

---

## Release 1, Sprint 4 — Pixel Pipeline

- **[SineEffectModule](sine-effect-module.md)** — a 2D sine effect that writes greyscale RGB values into a ProducerLayer. Controls: `frequency`, `amplitude`.
- **[PreviewModule](preview-module.md)** — reads the blended output from a ConsumerLayer and logs a frame checksum.

## Release 1, Sprint 5 — Layer Refactor

- **[ProducerLayer](producer-layer.md)** — owns a double-buffered channels array that effects write into.
- **[ConsumerLayer](consumer-layer.md)** — blends all registered ProducerLayers into its own buffer.

## Release 1, Sprint 7 — ModuleManager and Persistence

- **[StatefulModule](stateful-module.md)** — base class for all modules. Defines the `setProps` / `setInput` / `loadState` / `saveState` contract. All four modules above were migrated to this base in Release 1, Sprint 7.
- **[ModuleManager](module-manager.md)** — runtime orchestrator. Reads `modules.json`, instantiates modules via the TypeRegistry, wires data-flow inputs, restores and persists state, and registers modules with the Scheduler.

---

## Adding a Module

Every Module requires, before it can be merged:

1. A doc page in this directory (`docs/modules/<name>.md`).
2. Non-trivial doctest cases covering its real behavior.
3. A JSON UI schema (`id`, `name`, control definitions).
4. A footprint report showing it fits within the ESP32 classic budget.

See [Standards and Guidelines](../standards-and-guidelines.md#definition-of-done-for-a-module) for the full checklist.
