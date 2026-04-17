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
ProducerLayer (parent)
  └─ SineEffectModule (child, writes pixels into ProducerLayer)

ConsumerLayer (blends all ProducerLayers)
  └─ PreviewModule (shows the blended output in the browser)
```

1. **ProducerLayer** — allocates the pixel buffer. One ProducerLayer per group of effects.
2. **Effect module** (e.g. SineEffectModule) — writes RGB pixels into its ProducerLayer each tick.
3. **ConsumerLayer** — blends all ProducerLayer outputs into a single frame.
4. **PreviewModule** — streams the blended frame to the browser's WebGL canvas over WebSocket.

---

## Module categories

| Category | Examples | Purpose |
|---|---|---|
| `effect` | SineEffectModule | Generates pixel data, writes into a ProducerLayer |
| `modifier` | BrightnessModifierModule | Reads pixel data, modifies it in-place |
| `layout` | ProducerLayer, ConsumerLayer | Owns pixel buffers, mediates data flow |
| `driver` | *(future)* | Sends pixel data to real hardware |
| `system` | SystemStatusModule | Reports device health; permanent on all platforms |
| `network` | NetworkModule, WifiStaModule, WifiApModule, EthernetModule | Network connectivity; permanent on ESP32 |

---

## Module reference pages

Detailed per-module documentation:

- [StatefulModule](../../modules/stateful-module.md) — base class for all modules
- [ModuleManager](../../modules/module-manager.md) — owns and manages all modules
- [ProducerLayer](../../modules/producer-layer.md) — pixel buffer owner
- [ConsumerLayer](../../modules/consumer-layer.md) — blends producers
- [SineEffectModule](../../modules/sine-effect-module.md) — RGB 2D sine effect
- [BrightnessModifierModule](../../modules/brightness-mod-module.md) — per-pixel brightness modifier
- [PreviewModule](../../modules/preview-module.md) — WebGL canvas preview
- [SystemStatusModule](../../modules/system-info-module.md) — heap, CPU, and health reporting
- [Key-Value Store](../../modules/key-value.md) — generic typed key-value store

---

## The `enabled` control

Every module has an **enabled** checkbox (added automatically). When unchecked:
- The module's `loop()` is skipped each tick.
- The module stays in memory — its configuration and state are preserved.
- Children of a disabled parent are also skipped.

This is useful for temporarily disabling an effect without removing it.
