# projectMM — Modules

> This section documents each Module: what it does, its controls, and any platform constraints. The module system is described in [developer-guide/architecture.md](../developer-guide/architecture.md); the Module lifecycle in the same document under [Module Lifecycle](../developer-guide/architecture.md#module-lifecycle).

---

## Core infrastructure

- **[StatefulModule](stateful-module.md)** — base class for all modules. Defines the `setProps` / `setInput` / `loadState` / `saveState` / `addControl` contract.
- **[ModuleManager](module-manager.md)** — runtime orchestrator. Reads `state/modulemanager.json`, instantiates modules via the TypeRegistry, wires data-flow inputs, restores and persists state, and registers modules with the Scheduler.

---

## Pixel pipeline (lights domain)

- **[ProducerLayer](producer-layer.md)** — owns a double-buffered pixel array that effect modules write into. Child modules (effects) are registered under a ProducerLayer via `parent_id` and have their `loop()` triggered by the parent's dispatch.
- **[ConsumerLayer](consumer-layer.md)** — blends all registered ProducerLayers into its own buffer each tick. Drivers and preview modules read from a ConsumerLayer.
- **[SineEffectModule](sine-effect-module.md)** (`effect`) — a 2D sine wave that writes colored RGB values (R=x-axis, G=y-axis, B=diagonal) into a ProducerLayer. Controls: `frequency`, `amplitude`.
- **[RipplesEffectModule](ripples-effect-module.md)** (`effect`) — 2D radial sine-wave ripples radiating from the layer centre. Colour rotates along each wavefront via 120° R/G/B phase offsets. Controls: `speed`, `interval`.
- **[LinesEffectModule](lines-effect-module.md)** (`effect`) — a red vertical line and a green horizontal line sweep in sync at a configurable BPM, crossing diagonally across the grid. Control: `bpm`.
- **[BrightnessModifierModule](brightness-mod-module.md)** (`modifier`, will be renamed `BrightnessModifierModule` in Sprint 11) — reads a brightness scalar from the KvStore and applies it to a sine-wave pixel output. Demonstrates multi-producer blending and cross-module KvStore communication.
- **[PreviewModule](preview-module.md)** — reads the blended output from a ConsumerLayer and streams it to the browser's WebGL canvas via WebSocket binary frames.

---

## System modules

- **[SystemStatusModule](system-info-module.md)** (`system`, permanent) — samples heap usage, tick fps, core temperature, uptime, and device name every 500 ms; exposes them as live read-only display controls.

---

## Network modules (ESP32)

- **Network** (`network`, permanent on WiFi-capable ESP32) — top-level parent module for all network transports. Owns `WifiStaModule`, `WifiApModule`, and optionally `EthernetModule` as children. Manages the overall connection state.
- **WifiStaModule** (`network`, child of Network) — manages the ESP32 station (STA) connection to a known Wi-Fi network. Credentials (SSID, password) are entered via the UI and stored in LittleFS.
- **WifiApModule** (`network`, child of Network) — manages the ESP32 soft access point (AP). Active by default; gives the device its own `MM-XXXX` network and the `http://4.3.2.1` entry point.
- **EthernetModule** (`network`, child of Network, stub) — placeholder for a future W5500/LAN8720 wired EthernetModule connection. Real implementation deferred to Release 3.

---

## Shared infrastructure

- **[Key-Value Store](key-value.md)** — hot-path-optimized, fixed-capacity typed key/value table for scalar inter-module communication (brightness levels, beat flags, sensor readings). No wiring required; modules read and write by key name.

---

## Adding a Module

Every Module requires, before it can be merged:

1. A doc page in this directory (`docs/modules/<name>.md`).
2. Non-trivial doctest cases covering its real behavior.
3. A JSON UI schema (`id`, `name`, control definitions).
4. A footprint report showing it fits within the ESP32 classic budget.

See [developer-guide/standards.md — Definition of Done](../developer-guide/standards.md#definition-of-done-for-a-module) for the full checklist.
