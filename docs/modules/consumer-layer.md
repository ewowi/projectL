# ConsumerLayer

> Blends all registered ProducerLayers into its own pixel buffer each loop(). Drivers and preview modules read from this layer; they never hold pointers to specific effects. [Release 1, Sprint 7](../development/release-01.md#sprint-7-modulemanager-and-persistence) adds ModuleManager wiring via `setProps` and `setInput`.

---

## What it does

`ConsumerLayer` is a `Module` that owns one output `Channel`. On each `loop()` call it reads the latest frame from every registered `ProducerLayer` and blends them into its buffer using a **pixel-wise average**:

```
for each pixel i:
    output[i] = average of producers[j].pixels[i] for all j with a ready frame
```

If no source has published a frame yet, pixels are written as black (0, 0, 0). The result is published via an atomic pointer, making it safe for a consumer on a separate thread or core.

---

## Props and wiring (Release 1, Sprint 7)

| Parameter | Source | Default | Description |
|---|---|---|---|
| `width` | `setProps` | 0 | Buffer width in pixels; must be set before `setup()` |
| `height` | `setProps` | 0 | Buffer height in pixels; must be set before `setup()` |
| `source` | `setInput("source", ...)` | — | Registers a `ProducerLayer*` as a blend source |

The ModuleManager calls `setProps()` first, then `setInput()` for each `"inputs"` entry. Multiple sources can be registered by providing multiple `"source"` entries (or by calling `addSource()` directly in tests). `ConsumerLayer` has no persisted state.

## Direct wiring (tests / manual use)

```cpp
void addSource(ProducerLayer* src);
```

Called before `setup()`. Up to `kMaxConsumerSources` (8) sources can be registered. On `teardown()` the source list is cleared, so `addSource()` must be called again before the next `setup()`.

---

## Consumer interface

```cpp
Channel* readyChannel() const;  // atomic read — safe to call from any thread/core
```

Returns the latest blended frame, or `nullptr` before the first `loop()`.

---

## Lifecycle

| Phase | Action |
|---|---|
| construction | No allocation; `width` and `height` default to 0 |
| `setProps()` | Sets `width` and `height` from the `"props"` field in `state/modulemanager.json` |
| `setInput()` | Calls `addSource()` for each `"source"` input entry |
| `setup()` | Allocates the output pixel buffer |
| `loop()` | Blends all sources into the buffer and publishes |
| `teardown()` | Deletes the pixel buffer, clears `readyChannel()` to `nullptr`, resets source list |

---

## Platform notes

- The blend loop is O(pixels × sources) per tick. For 16×16 pixels and 2 sources that is 512 iterations — fast on any platform.
- The source list is a fixed-size stack array (no heap allocation).
- `ConsumerLayer` owns a single buffer (no double buffer). This is safe as long as all modules run sequentially on the hot path. Thread-safe double buffering for the consumer is deferred until the threading model is fully separated.

---

## Build and run results

See [Release 1 — Proof of Concept](../development/release-01.md) for consolidated timings across all sprints.

**Sprint 5 summary — PC:** ~1.17 M fps own (0.9 µs blend of 16×16 pixels, 1 source). **ESP32:** ~12.7 K fps own (78 µs blend); the blend loop is O(pixels × sources) and scales linearly.

---

## Source

- [src/modules/layer/ConsumerLayer.h](https://github.com/ewowi/projectMM/blob/main/src/modules/layer/ConsumerLayer.h)
- [src/modules/layer/ProducerLayer.h](https://github.com/ewowi/projectMM/blob/main/src/modules/layer/ProducerLayer.h)
- [tests/test_layers.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_layers.cpp)
- [tests/test_module_manager.cpp](https://github.com/ewowi/projectMM/blob/main/tests/test_module_manager.cpp)
