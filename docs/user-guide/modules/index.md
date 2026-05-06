# Modules — User Reference

> This page explains what modules are and how to use them from the UI. For the technical architecture behind modules, see the [developer guide](../../developer-guide/architecture.md). To write your own module, see [add-a-module.md](../../developer-guide/add-a-module.md).

---

## What is a Module?

A Module is the unit of work in projectMM. Every running function — a light effect, a pixel blender, a WiFi connection, a system status reporter — is a module. Modules are:

- **Added and removed at runtime** — no reflashing needed.
- **Configured through the UI** — controls are rendered automatically from each module's schema.
- **Stateful** — their configuration (control values) is saved to the device and restored on next boot.
- **Hierarchical** — modules can have parent-child relationships. A child module's lifecycle is managed by its parent.

---

## The standard light pipeline

The most common module arrangement for light output:

```
EffectsLayer (parent)
  └─ SineEffectModule (child, writes pixels into EffectsLayer)

DriverLayer (blends all EffectsLayers)
  └─ PreviewModule (shows the blended output in the browser)
```

1. **EffectsLayer** — allocates the pixel buffer. One EffectsLayer per group of effects.
2. **Effect module** (e.g. SineEffectModule) — writes RGB pixels into its EffectsLayer each tick.
3. **DriverLayer** — blends all EffectsLayer outputs into a single frame.
4. **PreviewModule** — streams the blended frame to the browser's WebGL canvas over WebSocket.

---

## Module categories

| Category | Examples | Purpose |
|---|---|---|
| `effect` | SineEffectModule | Generates pixel data, writes into a EffectsLayer |
| `modifier` | BrightnessModifierModule | Reads pixel data, modifies it in-place |
| `layout` | EffectsLayer, DriverLayer | Owns pixel buffers, mediates data flow |
| `driver` | *(future)* | Sends pixel data to real hardware |
| `system` | SystemStatusModule, FirmwareUpdateModule | Reports device health; flashes firmware OTA; permanent on all platforms |
| `network` | [NetworkModule](../../modules/network/network-module.md), [WifiStaModule](../../modules/network/wifi-sta-module.md), [WifiApModule](../../modules/network/wifi-ap-module.md), [EthernetModule](../../modules/network/ethernet-module.md) | Network connectivity; permanent on ESP32 |

---

## Module reference pages

Detailed per-module documentation:

- [StatefulModule](../../modules/core/stateful-module.md) — base class for all modules
- [ModuleManager](../../modules/core/module-manager.md) — owns and manages all modules
- [Key-Value Store](../../modules/core/key-value.md) — generic typed key-value store
- [EffectsLayer](../../modules/layers/effects-layer.md) — pixel buffer owner
- [DriverLayer](../../modules/layers/driver-layer.md) — blends producers
- [GridLayout](../../modules/layouts/grid-layout.md) — 3D grid pixel layout
- [RingLayout](../../modules/layouts/ring-layout.md) — circular ring fixture; sparse virtual grid
- [WheelLayout](../../modules/layouts/wheel-layout.md) — spoke-radial fixture; sparse virtual grid
- [XmasTreeLayout](../../modules/layouts/xmas-tree-layout.md) — triangular tree fixture; demonstrates 1:0 NO_VIRT mapping
- [SineEffectModule](../../modules/effects/sine-effect-module.md) — RGB 2D sine effect
- [RipplesEffectModule](../../modules/effects/ripples-effect-module.md) — radial ripple effect
- [LinesEffectModule](../../modules/effects/lines-effect-module.md) — sweeping lines effect
- [MirrorModifier](../../modules/modifiers/mirror-modifier.md) — folds axes for visual symmetry; static chain
- [CheckerboardModifier](../../modules/modifiers/checkerboard-modifier.md) — masks alternating pixels; static chain
- [ScrollModifier](../../modules/modifiers/scroll-modifier.md) — scrolls the layer buffer over time; dynamic chain
- [PreviewModule](../../modules/drivers/preview-module.md) — WebGL canvas preview
- [SystemStatusModule](../../modules/system/system-info-module.md) — heap, CPU, and health reporting
- [FirmwareUpdateModule](../../modules/system/firmware-update-module.md) — OTA firmware flashing via file upload or URL; shows progress as live controls
- [NetworkModule](../../modules/network/network-module.md) — device name and MAC address; puts radio into AP+STA mode
- [WifiStaModule](../../modules/network/wifi-sta-module.md) — connects to an existing Wi-Fi network (STA mode)
- [WifiApModule](../../modules/network/wifi-ap-module.md) — hosts an open Wi-Fi access point for recovery
- [EthernetModule](../../modules/network/ethernet-module.md) — Ethernet placeholder (not yet implemented)

---

## Test status

Every module has automated test coverage. Current results:

- [Unit Test Results](../../status/test-results.md) — 205 tests across 16 feature areas; run on every build
- [Status](../../status/index.md) — deploy pipeline and live test results on PC and ESP32 hardware

Each module reference page below includes a **Test coverage** section linking directly to the relevant test sections.

---

## The `enabled` control

Every module has an **enabled** checkbox (added automatically). When unchecked:
- The module's `loop()` is skipped each tick.
- The module stays in memory — its configuration and state are preserved.
- Children of a disabled parent are also skipped.

This is useful for temporarily disabling an effect without removing it.
