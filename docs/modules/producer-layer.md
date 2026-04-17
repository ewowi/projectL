# ProducerLayer

> Owns a double-buffered pixel array that an effect writes into. Introduced in [Release 1, Sprint 5](../development/release-01.md#sprint-5-layer-refactor) as part of the Layer refactor — effects no longer manage their own buffers, and consumers never hold pointers to specific effect types. [Release 1, Sprint 7](../development/release-01.md#sprint-7-modulemanager-and-persistence) adds ModuleManager wiring via `setProps`.

---

## What it does

`ProducerLayer` is a `Module` that owns two `Channel` buffers (the double buffer). An effect calls `acquireWriteBuffer()` to get the current write slot, fills it with pixels, then calls `publish()` to make it visible atomically. A consumer (typically a `ConsumerLayer`) calls `readyChannel()` to get the latest completed frame without a lock.

`ProducerLayer::loop()` itself is a no-op. However, because child modules (e.g. `SineEffectModule`) are registered as children of a `ProducerLayer` via `parent_id`, the Scheduler's parent-child dispatch calls each child's `loop()` immediately after the parent. The net effect: the parent's loop costs nothing, and children run in parent-first order within the same tick.

---

## Effect interface

```cpp
Channel* acquireWriteBuffer();  // get the write slot for this tick
void     publish();             // publish the just-written buffer and advance the write index
```

Call order per tick: `acquireWriteBuffer()` → fill pixels → `publish()`. Do not hold the pointer across ticks.

## Consumer interface

```cpp
Channel* readyChannel() const;  // atomic read — safe to call from any thread/core
```

Returns the latest completed frame, or `nullptr` before the first `publish()`.

---

## Props (Release 1, Sprint 7)

| Parameter | Source | Default | Description |
|---|---|---|---|
| `width` | `setProps` | 0 | Buffer width in pixels; must be set before `setup()` |
| `height` | `setProps` | 0 | Buffer height in pixels; must be set before `setup()` |

Props are injected by the ModuleManager from the `"props"` field in `state/modulemanager.json`. `ProducerLayer` has no persisted state (`saveState` / `loadState` are not overridden).

---

## Lifecycle

| Phase | Action |
|---|---|
| construction | No allocation; `width` and `height` default to 0 |
| `setProps()` | Sets `width` and `height` from the `"props"` field in `state/modulemanager.json` |
| `setup()` | Allocates both pixel buffers (`new RGB[width * height]` × 2) |
| `loop()` | No-op |
| `teardown()` | Deletes both pixel buffers; clears `readyChannel()` to `nullptr` |

---

## Platform notes

- Allocation is `new`/`delete` via `setup()`/`teardown()` — no heap use outside the active window.
- The atomic hand-off is lock-free on both ESP32 (Xtensa) and PC (x86/ARM).
- `loop()` is a no-op so the module contributes near-zero to scheduler tick time.

---

## Build and run results

See [Release 1 — Proof of Concept](../development/release-01.md) for consolidated timings across all sprints.

**Sprint 5 summary — PC:** ~38 M fps own (no-op loop; measured time is scheduler overhead). **ESP32:** ~1.67 M fps own (~0.6 µs, same reason).

---

## Source

- [src/modules/layer/ProducerLayer.h](https://github.com/ewowi/projectMM/blob/main/src/modules/layer/ProducerLayer.h)
- [src/modules/layer/Channel.h](https://github.com/ewowi/projectMM/blob/main/src/modules/layer/Channel.h)
- [src/modules/layer/RGB.h](https://github.com/ewowi/projectMM/blob/main/src/modules/layer/RGB.h)
- [tests/test_layers.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_layers.cpp)
- [tests/test_module_manager.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_module_manager.cpp)
