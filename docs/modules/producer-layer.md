# ProducerLayer

> Owns a double-buffered pixel array that an effect writes into. Introduced in phase 4 as part of the Layer refactor — effects no longer manage their own buffers, and consumers never hold pointers to specific effect types.

---

## What it does

`ProducerLayer` is a `Module` that owns two `Channel` buffers (the double buffer). An effect calls `acquireWriteBuffer()` to get the current write slot, fills it with pixels, then calls `publish()` to make it visible atomically. A consumer (typically a `ConsumerLayer`) calls `readyChannel()` to get the latest completed frame without a lock.

`ProducerLayer::loop()` is a no-op — the effect that writes into it drives all activity.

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

## Lifecycle

| Phase | Action |
|---|---|
| construction | Stores `width` and `height`; no allocation |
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

See [build-and-runtime.md](build-and-runtime.md) for consolidated timings across all phases.

**Phase 4 summary — PC:** ~38 M fps own (no-op loop; measured time is scheduler overhead). **ESP32:** ~1.67 M fps own (~0.6 µs, same reason).

---

## Source

- [src/modules/layer/ProducerLayer.h](../../src/modules/layer/ProducerLayer.h)
- [src/modules/layer/Channel.h](../../src/modules/layer/Channel.h)
- [src/modules/layer/RGB.h](../../src/modules/layer/RGB.h)
- [tests/test_phase4.cpp](../../tests/test_phase4.cpp)
