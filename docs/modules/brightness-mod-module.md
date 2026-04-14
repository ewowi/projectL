# BrightnessModModule

`BrightnessModModule` is a second effect module that generates a sine-wave pixel pattern modulated by a brightness scalar it reads from the [Key/Value Store](key-value.md) each tick. It demonstrates cross-module communication via KvStore and multi-producer blending via `ConsumerLayer`.

## Purpose

`SineEffectModule` publishes its current amplitude as a float under the key `"brightness"` after each `loop()`. `BrightnessModModule` reads that scalar and applies it as a multiplier to its own sine output. The two effects run at independent frequencies; their pixels are blended pixel-wise in a shared `ConsumerLayer`.

## Controls

| Key | UI type | Min | Max | Default | Description |
|---|---|---|---|---|---|
| `frequency` | slider | 0.0 | 5.0 | 2.0 | Sine wave spatial frequency (rad/pixel) |

State is persisted to `state/<id>.json` across reboots.

## Wiring

```json
{
  "id": "brightness1",
  "type": "BrightnessModModule",
  "props": { "frequency": 2.0 },
  "inputs": { "layer": "<ProducerLayer id>" }
}
```

The module must be wired to a `ProducerLayer` before `setup()` is called. The KvStore key `"brightness"` must be published by another module (typically `SineEffectModule`) before `loop()` runs; if absent, a default of `1.0` is used.

## KvStore dependency

| Key | Type | Direction | Default |
|---|---|---|---|
| `"brightness"` | `float` | read | `1.0f` |

Published by `SineEffectModule::loop()`. Absent on the first tick if `SineEffectModule` has not yet run.

## Multi-producer blending

To blend `BrightnessModModule` output with `SineEffectModule` output, wire both their `ProducerLayer`s to a single `ConsumerLayer` using distinct input key names:

```json
{
  "id": "consumer1",
  "type": "ConsumerLayer",
  "props": { "width": 16, "height": 16 },
  "inputs": {
    "source":  "<producer for SineEffectModule>",
    "source2": "<producer for BrightnessModModule>"
  }
}
```

`ConsumerLayer.setInput` accepts any key that begins with `"source"`, allowing up to `kMaxConsumerSources` (8) producers to be wired via `"source"`, `"source2"`, … `"source8"`.

## Pixel formula

```
brightness = KvStore::instance().getFloat("brightness", 1.0f)
v          = sin(frequency * (x + y + tick))   // [-1, 1]
scaled     = brightness * (v + 1.0f) * 0.5f    // [0, brightness]
pixel      = (uint8_t)(scaled * 255.0f)
```

When `brightness == 0` all pixels are black. When `brightness == 1` the output is a full-range sine wave.

## Footprint

| Platform | `sizeof` |
|---|---|
| PC (64-bit) | 480 B |
| ESP32 | 308 B |

The `controls_[8]` array in `StatefulModule` dominates the difference between PC and ESP32 pointer widths.

## Health report

```
tick=42 brightness=0.75 checksum=12345
```

- `tick` — loop count since last `setup()`
- `brightness` — last value read from KvStore
- `checksum` — sum of all pixel R values in the ready channel
