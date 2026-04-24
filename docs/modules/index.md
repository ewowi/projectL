# projectMM — Modules

> This section documents each Module: what it does, its controls, and any platform constraints. The module system is described in [developer-guide/architecture.md](../developer-guide/architecture.md); the Module lifecycle in the same document under [Module Lifecycle](../developer-guide/architecture.md#module-lifecycle).

---

## Core infrastructure

- **[StatefulModule](core/stateful-module.md)** — base class for all modules. Defines the `setProps` / `setInput` / `loadState` / `saveState` / `addControl` contract.
- **[ModuleManager](core/module-manager.md)** — runtime orchestrator. Reads `state/modulemanager.json`, instantiates modules via the TypeRegistry, wires data-flow inputs, restores and persists state, and registers modules with the Scheduler.
- **[Key-Value Store](core/key-value.md)** — hot-path-optimized, fixed-capacity typed key/value table for scalar inter-module communication (brightness levels, beat flags, sensor readings). No wiring required; modules read and write by key name.

---

## Layers

- **[EffectsLayer](layers/effects-layer.md)** — owns a double-buffered pixel array that effect modules write into. Supports fractional sizing from a DriverLayer via `start`/`end` props.
- **[DriverLayer](layers/driver-layer.md)** — blends all registered EffectsLayers into its own buffer each tick. Buffer size is driven by child Layout modules via `onChildrenReady()`.

---

## Layouts

- **[GridLayout](layouts/grid-layout.md)** (`layout`) — a regular 3D grid; declares its `width × height × depth` extent to the parent DriverLayer. First concrete Layout implementation.
- **[RingLayout](layouts/ring-layout.md)** (`layout`) — N LEDs arranged in a circle on a sparse `(2r+1)^2` virtual grid. Reference non-rectangular fixture.
- **[WheelLayout](layouts/wheel-layout.md)** (`layout`) — spokes x ledsPerSpoke LEDs as radial lines from centre on a sparse square virtual grid.
- **[XmasTreeLayout](layouts/xmas-tree-layout.md)** (`layout`) — triangular tree fixture; row `r` has `2r+1` LEDs. Demonstrates the 1:0 `NO_VIRT` path in `PhysMap`.

---

## Effects

- **[SineEffectModule](effects/sine-effect-module.md)** (`effect`) — a 2D sine wave that writes colored RGB values (R=x-axis, G=y-axis, B=diagonal) into an EffectsLayer. Controls: `frequency`, `amplitude`.
- **[RipplesEffectModule](effects/ripples-effect-module.md)** (`effect`) — 2D radial sine-wave ripples radiating from the layer centre. Colour rotates along each wavefront via 120° R/G/B phase offsets. Controls: `speed`, `interval`.
- **[LinesEffectModule](effects/lines-effect-module.md)** (`effect`) — a red vertical line and a green horizontal line sweep in sync at a configurable BPM. Control: `bpm`.

---

## Modifiers

- **[MirrorModifier](modifiers/mirror-modifier.md)** (`modifier`) — folds one or more axes of the layer buffer; halves buffer size per mirrored axis and reflects output symmetrically. Static chain.
- **[CheckerboardModifier](modifiers/checkerboard-modifier.md)** (`modifier`) — masks alternating pixels (`(x+y+z) % 2 == 1` goes black) without changing buffer dimensions. Static chain.
- **[ScrollModifier](modifiers/scroll-modifier.md)** (`modifier`) — shifts the layer buffer along configurable axes each frame with wrap-around. Dynamic chain.

---

## Drivers

- **[PreviewModule](drivers/preview-module.md)** — reads the blended output from a DriverLayer and streams it to the browser's WebGL canvas via WebSocket binary frames.

---

## System

- **[SystemStatusModule](system/system-info-module.md)** (`system`, permanent) — samples heap usage, tick fps, core temperature, uptime, and device name every 500 ms; exposes them as live read-only display controls.

---

## Network modules (ESP32)

- **Network** (`network`, permanent on WiFi-capable ESP32) — top-level parent module for all network transports. Owns `WifiStaModule`, `WifiApModule`, and optionally `EthernetModule` as children.
- **WifiStaModule** (`network`, child of Network) — manages the ESP32 station (STA) connection to a known Wi-Fi network.
- **WifiApModule** (`network`, child of Network) — manages the ESP32 soft access point (AP). Active by default; gives the device its own `MM-XXXX` network and the `http://4.3.2.1` entry point.
- **EthernetModule** (`network`, child of Network, stub) — placeholder for a future wired Ethernet connection.

---

## Adding a Module

Every Module requires, before it can be merged:

1. A doc page in the appropriate subdirectory (`docs/modules/<category>/<name>.md`).
2. Non-trivial doctest cases covering its real behavior.
3. A JSON UI schema (`id`, `name`, control definitions).
4. A footprint report showing it fits within the ESP32 classic budget.

See [developer-guide/standards.md — Definition of Done](../developer-guide/standards.md#definition-of-done-for-a-module) for the full checklist.
