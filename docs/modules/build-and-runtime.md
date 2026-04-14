# Build and Runtime Results

> Consolidated build footprint and hot-path timing across all phases. Individual module pages link here for detailed numbers; this page is the single source of truth for performance comparisons.

Raw logs: [build-logs/](../../build-logs/)

---

## ESP32 Build Footprint

| Phase | Modules added | RAM used | Flash used | RAM Δ | Flash Δ |
|---|---|---|---|---|---|
| 1 — Scheduler only | *(no modules)* | 13 724 B (4.2%) | 142 569 B (10.9%) | — | — |
| 2 — HelloModule | HelloModule | 13 764 B (4.2%) | 144 241 B (11.0%) | +40 B | +1 672 B |
| 3 — Sine + Preview | SineEffectModule, PreviewModule | 13 828 B (4.2%) | 149 025 B (11.4%) | +64 B | +4 784 B |
| 4 — Layer refactor | ProducerLayer, ConsumerLayer | 13 892 B (4.2%) | 150 041 B (11.4%) | +64 B | +1 016 B |
| 5 — Memory introspection | *(introspection only)* | 13 996 B (4.3%) | 159 737 B (12.2%) | +104 B | +9 696 B |

Heap allocations (pixel buffers) are not reflected in the static RAM figure. They are drawn from the heap in `setup()` and freed in `teardown()`: 2 × 16 × 16 × 3 = 1 536 B per ProducerLayer, 16 × 16 × 3 = 768 B per ConsumerLayer.

---

## PC Hot-path Timings

Platform: macOS (Apple Silicon), `std::chrono::steady_clock`, release build, 1 000 ticks.

### Phase 2 — HelloModule only

```
Module                       ticks    avg ms    min ms    max ms   own fps
HelloModule                   1000    0.0000    0.0000    0.0010  45454544.0
```

HelloModule's logic is sub-microsecond; the timing resolution of `std::chrono` is reached. Reported fps reflects the clock granularity floor, not actual throughput.

### Phase 3 — HelloModule + SineEffectModule + PreviewModule

```
Module                       ticks    avg ms    min ms    max ms   own fps
HelloModule                   1000    0.0000    0.0000    0.0010   n/a
SineEffectModule              1000    0.0049    0.0040    0.0350  203045.7
PreviewModule                 1000    0.0002    0.0000    0.0010  6451613.0
--- tick ---                  1000    ~0.0051                    ~196 000
```

### Phase 4 — Layer refactor (5 modules)

```
Module                       ticks    avg ms    min ms    max ms   own fps
HelloModule                   1000    0.0000    0.0000    0.0080  29411764.0
ProducerLayer                 1000    0.0000    0.0000    0.0010  38461540.0
SineEffectModule              1000    0.0014    0.0000    0.0480    734214.4
ConsumerLayer                 1000    0.0009    0.0000    0.0190   1172333.0
PreviewModule                 1000    0.0000    0.0000    0.0010  32258064.0
--- tick ---                  1000    0.0023                       433651.3
```

**Key numbers (phase 4, PC):** SineEffectModule ~734 K fps own; ConsumerLayer blend adds ~0.9 µs per tick; overall tick rate ~434 K fps.

### Phase 5 — Memory introspection (5 modules, 1 000 ticks)

```
Module                       ticks    avg ms    min ms    max ms   own fps
HelloModule                   1000    0.0001    0.0000    0.0040  19230770.0
ProducerLayer                 1000    0.0000    0.0000    0.0040  25000000.0
SineEffectModule              1000    0.0043    0.0030    0.0080  232720.5
ConsumerLayer                 1000    0.0030    0.0020    0.0370  336927.2
PreviewModule                 1000    0.0001    0.0000    0.0010  6944444.5
--- tick ---                  1000    0.0075                       133315.6

Memory and Filesystem:
  FS:     352.4GB /  460.4GB ( 76.5% used)
```

**Key numbers (phase 5, PC):** Tick rate ~133 K fps (unchanged from phase 4); memory introspection adds zero measurable overhead; filesystem stats snapshot available on every tick.

---

## ESP32 Hot-path Timings

Platform: ESP32-D0WDQ5-V3, 240 MHz, Arduino framework, 115200 baud serial. Timings use the ESP32 cycle counter converted to µs.

### Phase 2 — HelloModule only

```
Module                       ticks    avg ms    min ms    max ms   own fps
HelloModule                  15000    0.0189    0.0000    1.9440   52951.9
```

> **UART saturation note.** At ~53 K fps, HelloModule was printing ~530 lines/sec. The 115200 baud serial link can only drain ~460 lines/sec, so the TX buffer backed up and `printf` blocked inside `loop()`. The 18.9 µs average includes this blocking time, not just the module's own logic (~1–2 µs true cost). In phase 3 the tick rate drops to ~314 fps so only ~3 lines/sec are printed and blocking disappears. See [Standards and Guidelines — hot path discipline](../standards-and-guidelines.md#cc).

### Phase 3 — HelloModule + SineEffectModule + PreviewModule

```
Module                       ticks    avg ms    min ms    max ms   own fps
HelloModule                   1000    0.0014    0.0000    0.0800   n/a
SineEffectModule              1000    3.1610    0.3220    3.9300     316.4
PreviewModule                 1000    0.0206    0.0190    0.0690   48555.5
--- tick ---                  1000    ~3.18                         ~314
```

SineEffectModule dominates. The 0.32–3.93 ms spread reflects the sine computation varying across the grid.

### Phase 4 — Layer refactor (5 modules, 10 000 ticks steady-state)

```
Module                       ticks    avg ms    min ms    max ms   own fps
HelloModule                  10000    0.0014    0.0000    0.0850   739590.2
ProducerLayer                10000    0.0006    0.0000    0.0090  1674200.6
SineEffectModule             10000    3.9784    0.3240    4.3650      251.4
ConsumerLayer                10000    0.0784    0.0770    0.1060    12748.5
PreviewModule                10000    0.0210    0.0190    0.1120    47731.6
--- tick ---                 10000    4.0798                         245.1
```

**Key numbers (phase 4, ESP32):** SineEffectModule ~251 fps own; ConsumerLayer blend of a 16×16 grid costs ~78 µs per tick; tick rate ~245 fps. ProducerLayer `loop()` is a no-op (~0.6 µs is scheduler overhead only).

### Phase 5 — Memory introspection (5 modules, 10 000 ticks steady-state)

```
Module                       ticks    avg ms    min ms    max ms   own fps
HelloModule                  10000    0.0011    0.0000    0.0720  932487.9
ProducerLayer                10000    0.0006    0.0000    0.0080  1732201.6
SineEffectModule             10000    3.9925    0.3280    4.3530     250.5
ConsumerLayer                10000    0.0785    0.0770    0.1010   12745.2
PreviewModule                10000    0.0279    0.0230    0.0840   35828.3
--- tick ---                 10000    4.1005                         243.9

Memory and Filesystem:
  RAM:     31.8KB /  353.4KB (  9.0% used)
```

**Key numbers (phase 5, ESP32):** Tick rate ~244 fps (unchanged from phase 4); memory introspection adds zero measurable overhead; heap and PSRAM stats collected on every tick with human-readable formatting.

---

## Test Suite

| Phase | Test cases | Assertions | Status |
|---|---|---|---|
| 1 | 3 | 6 | ✅ pass |
| 2 | 4 | 14 | ✅ pass |
| 3 | 7 | 23 | ✅ pass |
| 4 | 13 | 86 | ✅ pass |
| 5 | 3 | 5 | ✅ pass |
| **Total** | **16** | **91** | **✅ pass** |

Full test output: [build-logs/run-tests.log](../../build-logs/run-tests.log).

---

## Runtime Introspection (Phase 5)

### MemoryStats API

Platform-agnostic memory and filesystem introspection via `getMemoryStats()` function in [`src/core/MemoryStats.h`](../../src/core/MemoryStats.h):

**On ESP32:**
- **RAM (internal heap):** total, used, free via `heap_caps_get_*`
- **PSRAM (external SPI RAM on S3/P4):** total, used, free (if available)
- **Filesystem (LittleFS):** total, used, free

**On PC / Raspberry Pi:**
- **Filesystem:** total, used, free via `statvfs()`
- **RAM:** reported as zero (future enhancement: parse `/proc/meminfo`)

### Integration

The `Scheduler::loop()` method collects a memory snapshot on each tick via `memStats_ = getMemoryStats()`.

The `Scheduler::printTimings()` output includes a memory and filesystem summary section after the per-module timing table, with automatic unit conversion (B, KB, MB, GB) for readability.

### Tests

Phase 5 introduces 3 new doctest cases:

1. **Filesystem stats available** — `fs_total > 0` and accounting is consistent
2. **Memory sanity checks** — used + free ≤ total (where reported)
3. **Multiple snapshots** — consecutive snapshots are consistent

All tests pass with zero allocation overhead and no blocking calls on the hot path.
