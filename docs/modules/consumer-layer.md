# ConsumerLayer

> Blends all registered ProducerLayers into its own pixel buffer each loop(). Drivers and preview modules read from this layer; they never hold pointers to specific effects.

---

## What it does

`ConsumerLayer` is a `Module` that owns one output `Channel`. On each `loop()` call it reads the latest frame from every registered `ProducerLayer` and blends them into its buffer using a **pixel-wise average**:

```
for each pixel i:
    output[i] = average of producers[j].pixels[i] for all j with a ready frame
```

If no source has published a frame yet, pixels are written as black (0, 0, 0). The result is published via an atomic pointer, making it safe for a consumer on a separate thread or core.

---

## Wiring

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
| construction | Stores `width` and `height`; no allocation |
| wiring | `addSource()` calls populate the source list |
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

See [build-and-runtime.md](build-and-runtime.md) for consolidated timings across all phases.

**Phase 4 summary — PC:** ~1.17 M fps own (0.9 µs blend of 16×16 pixels, 1 source). **ESP32:** ~12.7 K fps own (78 µs blend); the blend loop is O(pixels × sources) and scales linearly.

---

## Source

- [src/modules/layer/ConsumerLayer.h](../../src/modules/layer/ConsumerLayer.h)
- [src/modules/layer/ProducerLayer.h](../../src/modules/layer/ProducerLayer.h)
- [tests/test_phase4.cpp](../../tests/test_phase4.cpp)
