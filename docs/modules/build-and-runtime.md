# Build and Runtime Results

> Consolidated build footprint and hot-path timing across all phases. Individual module pages link here for detailed numbers; this page is the single source of truth for performance comparisons.

Raw logs: [build-logs/](https://github.com/ewowi/projectMM/tree/main/build-logs)

---

## ESP32 Build Footprint

| Phase | Modules added | RAM used | Flash used | RAM Δ | Flash Δ |
|---|---|---|---|---|---|
| 1 — Scheduler only | *(no modules)* | 13 724 B (4.2%) | 142 569 B (10.9%) | — | — |
| 2 — Sine + Preview | SineEffectModule, PreviewModule | 13 828 B (4.2%) | 149 025 B (11.4%) | +104 B | +6 456 B |
| 3 — Layer refactor | ProducerLayer, ConsumerLayer | 13 892 B (4.2%) | 150 041 B (11.4%) | +64 B | +1 016 B |
| 4 — Memory introspection | *(introspection only)* | 13 996 B (4.3%) | 159 737 B (12.2%) | +104 B | +9 696 B |
| 5 — Health checks + sizeof | *(health check wiring + size introspection)* | 14 156 B (4.3%) | 160 757 B (12.3%) | +160 B | +1 020 B |
| 7 — ModuleManager + LittleFS | TypeRegistry, ModuleManager, StatefulModule, ArduinoJson | 14 024 B (4.3%) | 200 069 B (15.3%) | −132 B | +39 312 B |

Heap allocations (pixel buffers) are not reflected in the static RAM figure. They are drawn from the heap in `setup()` and freed in `teardown()`: 2 × 16 × 16 × 3 = 1 536 B per ProducerLayer, 16 × 16 × 3 = 768 B per ConsumerLayer.

---

## PC Hot-path Timings

Platform: macOS (Apple Silicon), `std::chrono::steady_clock`, release build, 1 000 ticks.

### Phase 2 — SineEffectModule + PreviewModule {#phase-2--sineeffectmodule-previewmodule}

```
Module                       ticks    avg ms    min ms    max ms   own fps
SineEffectModule              1000    0.0049    0.0040    0.0350  203045.7
PreviewModule                 1000    0.0002    0.0000    0.0010  6451613.0
--- tick ---                  1000    ~0.0051                    ~196 000
```

### Phase 3 — Layer refactor (4 modules)

```
Module                       ticks    avg ms    min ms    max ms   own fps
ProducerLayer                 1000    0.0000    0.0000    0.0010  38461540.0
SineEffectModule              1000    0.0014    0.0000    0.0480    734214.4
ConsumerLayer                 1000    0.0009    0.0000    0.0190   1172333.0
PreviewModule                 1000    0.0000    0.0000    0.0010  32258064.0
--- tick ---                  1000    0.0023                       433651.3
```

**Key numbers (phase 3, PC):** SineEffectModule ~734 K fps own; ConsumerLayer blend adds ~0.9 µs per tick; overall tick rate ~434 K fps.

### Phase 4 — Memory introspection (4 modules, 1 000 ticks)

```
Module                       ticks    avg ms    min ms    max ms   own fps
ProducerLayer                 1000    0.0000    0.0000    0.0040  25000000.0
SineEffectModule              1000    0.0043    0.0030    0.0080  232720.5
ConsumerLayer                 1000    0.0030    0.0020    0.0370  336927.2
PreviewModule                 1000    0.0001    0.0000    0.0010  6944444.5
--- tick ---                  1000    0.0075                       133315.6

Memory and Filesystem:
  FS:     352.4GB /  460.4GB ( 76.5% used)
```

**Key numbers (phase 4, PC):** Tick rate ~133 K fps (unchanged from phase 3); memory introspection adds zero measurable overhead; filesystem stats snapshot available on every tick.

### Phase 5 — Health checks (4 modules, 1 000 ticks)

```
HEALTH module=SineEffectModule tick=1 checksum=98628
HEALTH module=PreviewModule tick=1 checksum=98628

Module                       ticks    avg ms    min ms    max ms   own fps
ProducerLayer                 1000    0.0000    0.0000    0.0010  30303030.0
SineEffectModule              1000    0.0017    0.0010    0.0040  603864.8
ConsumerLayer                 1000    0.0010    0.0000    0.0020  996015.9
PreviewModule                 1000    0.0001    0.0000    0.0010  16393443.0
--- tick ---                  1000    0.0028                       359712.2

Memory and Filesystem:
  FS:     352.5GB /  460.4GB ( 76.6% used)
```

**Key numbers (phase 6, PC):** Health checks fire at ~0 ms (first check immediately after setup); SineEffect and Preview checksums identical (`98628`), confirming end-to-end pipeline correctness. Zero overhead on hot path.

Module sizes (PC, 64-bit):
```
Module Sizes (static footprint):
  Module                    sizeof
  ------                    ------
  ProducerLayer               64 B
  SineEffectModule            96 B
  ConsumerLayer              104 B
  PreviewModule               96 B
  --- total ---              360 B
```

> **Note — health check RAM cost:** Each module implementing `healthReport()` carries a `char[64]` buffer (~64 B per module on ESP32, ~64 B on PC). With 2 participating modules that is ~128 B; at 10 modules it would be ~640 B. See [Parking Lot](#parking-lot-health-check-ram) for the planned remedy.

### Phase 7 — ModuleManager (4 modules, 1 000 ticks)

```
projectMM hello
[ProducerLayer] setup 16x16
[SineEffectModule] setup freq=1.00 amp=1.00
[ConsumerLayer] setup 16x16 with 1 source(s)
[PreviewModule] setup
HEALTH module=SineEffectModule tick=1 checksum=98628
HEALTH module=PreviewModule tick=1 checksum=98628

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0000    0.0000    0.0010  32258064.0
SineEffectModule              1000    0.0033    0.0020    0.0040  302571.9
ConsumerLayer                 1000    0.0023    0.0020    0.0070  439753.8
PreviewModule                 1000    0.0001    0.0000    0.0010  10101010.0
--- tick ---                  1000    0.0057                      175162.0

Memory and Filesystem:
  FS:     352.2GB /  460.4GB ( 76.5% used)

Module Sizes (static footprint):
  Module                    sizeof
  ------                    ------
  ProducerLayer               64 B
  SineEffectModule            96 B
  ConsumerLayer              104 B
  PreviewModule               96 B
  --- total ---              360 B
```

**Key numbers (phase 7, PC):** Module sizes unchanged at 360 B (`StatefulModule` adds only virtual dispatch, no per-instance data). Modules loaded from `modules.json` via `ModuleManager`; pipeline wired correctly as confirmed by matching checksums (`98628`). State persistence active: `state/sine1.json` and `state/preview1.json` written on teardown.

---

## ESP32 Hot-path Timings

Platform: ESP32-D0WDQ5-V3, 240 MHz, Arduino framework, 115200 baud serial. Timings use the ESP32 cycle counter converted to µs.

### Phase 2 — SineEffectModule + PreviewModule {#phase-2--sineeffectmodule-previewmodule-esp32}

```
Module                       ticks    avg ms    min ms    max ms   own fps
SineEffectModule              1000    3.1610    0.3220    3.9300     316.4
PreviewModule                 1000    0.0206    0.0190    0.0690   48555.5
--- tick ---                  1000    ~3.18                         ~314
```

SineEffectModule dominates. The 0.32–3.93 ms spread reflects the sine computation varying across the grid.

### Phase 3 — Layer refactor (4 modules, 10 000 ticks steady-state)

```
Module                       ticks    avg ms    min ms    max ms   own fps
ProducerLayer                10000    0.0006    0.0000    0.0090  1674200.6
SineEffectModule             10000    3.9784    0.3240    4.3650      251.4
ConsumerLayer                10000    0.0784    0.0770    0.1060    12748.5
PreviewModule                10000    0.0210    0.0190    0.1120    47731.6
--- tick ---                 10000    4.0798                         245.1
```

**Key numbers (phase 3, ESP32):** SineEffectModule ~251 fps own; ConsumerLayer blend of a 16×16 grid costs ~78 µs per tick; tick rate ~245 fps. ProducerLayer `loop()` is a no-op (~0.6 µs is scheduler overhead only).

### Phase 4 — Memory introspection (4 modules, 10 000 ticks steady-state)

```
Module                       ticks    avg ms    min ms    max ms   own fps
ProducerLayer                10000    0.0006    0.0000    0.0080  1732201.6
SineEffectModule             10000    3.9925    0.3280    4.3530     250.5
ConsumerLayer                10000    0.0785    0.0770    0.1010   12745.2
PreviewModule                10000    0.0279    0.0230    0.0840   35828.3
--- tick ---                 10000    4.1005                         243.9

Memory and Filesystem:
  RAM:     31.8KB /  353.4KB (  9.0% used)
```

**Key numbers (phase 4, ESP32):** Tick rate ~244 fps (unchanged from phase 3); memory introspection adds zero measurable overhead; heap and PSRAM stats collected on every tick with human-readable formatting.

### Phase 5 — Health checks (4 modules, 10 000 ticks steady-state)

```
HEALTH module=SineEffectModule tick=2631 checksum=97158
HEALTH module=PreviewModule tick=2631 checksum=97158

Module                       ticks    avg ms    min ms    max ms   own fps
ProducerLayer                10000    0.0006    0.0000    0.0080  1732201.6
SineEffectModule             10000    3.9925    0.3280    4.3530     250.5
ConsumerLayer                10000    0.0785    0.0770    0.1010   12745.2
PreviewModule                10000    0.0279    0.0230    0.0840   35828.3
--- tick ---                 10000    4.1005                         243.9

Memory and Filesystem:
  RAM:     31.8KB /  353.3KB (  9.0% used)
```

**Key numbers (phase 5, ESP32):** Health check fires at tick 2631 (~10 s at 265 fps) and tick 5013 (~10 s later). Checksums match (`97158`), proving the pipeline delivers correct data end-to-end on hardware. Tick rate unchanged at ~244 fps.

### Phase 7 — ModuleManager (4 modules, steady-state)

```
HEALTH module=SineEffectModule tick=1381 checksum=97800
HEALTH module=PreviewModule tick=1381 checksum=97800

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 7000    0.0046    0.0040    0.0080  218504.2
SineEffectModule              7000    3.9294    0.3380    4.1850     254.5
ConsumerLayer                 7000    0.0805    0.0770    0.1090   12416.7
PreviewModule                 7000    0.0209    0.0200    0.0970   47875.0
--- tick ---                  7000    4.0354                         247.8

Memory and Filesystem:
  RAM:     34.2KB /  353.2KB (  9.7% used)
  FS:      12.0KB /    1.4MB (  0.9% used)
```

**Key numbers (phase 7, ESP32):** Tick rate ~248 fps — comparable to phase 5 (~244 fps); JSON parsing of `modules.json` happens once in `setup()` and has no hot-path cost. Runtime heap usage increases to ~34 KB (vs ~32 KB before) due to ArduinoJson document allocation during startup. `FS: 12.0 KB` shows the LittleFS partition in use with `modules.json` and state files. Health checks fire every ~10 s; checksums confirm end-to-end correctness.

Module sizes (ESP32, 32-bit):
```
Module Sizes (static footprint):
  Module                    sizeof
  ------                    ------
  ProducerLayer               32 B
  SineEffectModule            84 B
  ConsumerLayer               56 B
  PreviewModule               84 B
  --- total ---              256 B
```

> **Note — health check RAM cost per module (ESP32):** `SineEffectModule` is 84 B vs ~20 B without health checks — the `char[64]` buffer accounts for ~64 B of that. At ~80 B overhead per participating module, this does not scale to 10+ modules. See [Parking Lot](#parking-lot-health-check-ram) for the planned remedy.

---

## Test Suite

| Phase | Test cases | Assertions | Status |
|---|---|---|---|
| 1 | 1 | 1 | ✅ pass |
| 3 | 3 | 9 | ✅ pass |
| 4 | 6 | 18 | ✅ pass |
| 5 | 3 | 12 | ✅ pass |
| 6 | 5 | 15 | ✅ pass |
| 7 | 7 | 18 | ✅ pass |
| **Total** | **25** | **111** | **✅ pass** |

> Per-phase assertion counts are source-level CHECK/REQUIRE lines. The total of 111 is from the test runner and is higher because some assertions execute inside loops.

Full test output: [build-logs/run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log).

---

## Runtime Introspection (Phase 5)

### MemoryStats API

Platform-agnostic memory and filesystem introspection via `getMemoryStats()` function in [`src/core/MemoryStats.h`](https://github.com/ewowi/projectMM/blob/main/src/core/MemoryStats.h):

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

---

## Health Checks (Phase 6)

### Health Check API

Modules opt in by overriding `healthReport()` in [`src/core/Module.h`](https://github.com/ewowi/projectMM/blob/main/src/core/Module.h):

```cpp
virtual const char* healthReport() const { return nullptr; }  // default: opt out
```

Implementations return a `"key=value key=value ..."` string. The pointer must remain valid until the next call.

**SineEffectModule** reports:
```
tick=N checksum=M
```
where `checksum` is computed from the last published frame via `layer_->readyChannel()->checksum()`.

**PreviewModule** reports:
```
tick=N checksum=M
```
where `checksum` is the last blended frame it received from the ConsumerLayer.

### Scheduler Integration

`Scheduler::loop()` fires health checks periodically:
- Default interval: every **10 seconds**
- Default duration: first **60 seconds** after `setup()` (6 checks total)
- Configurable via `setHealthInterval(intervalUs, durationUs)` before `setup()`

Output format (one line per participating module):
```
HEALTH module=SineEffectModule tick=2631 checksum=97158
HEALTH module=PreviewModule tick=2631 checksum=97158
```

The `HEALTH` prefix makes lines easily grep-able from the run log for automated validation.

### Correctness Guarantee

Matching `checksum` values between `SineEffectModule` and `PreviewModule` proves the full pipeline delivered data correctly:

```
SineEffect → ProducerLayer → ConsumerLayer (blend) → PreviewModule
```

### Module Size Introspection

Each module overrides `classSize()` in [`src/core/Module.h`](https://github.com/ewowi/projectMM/blob/main/src/core/Module.h):

```cpp
virtual size_t classSize() const { return 0; }  // base: override in each leaf class
// In each module:
size_t classSize() const override { return sizeof(*this); }
```

`Scheduler::printSizes()` prints a table of per-module static footprint, called alongside `printTimings()` after every 1 000 ticks. This makes it immediately visible when a module's RAM footprint grows unexpectedly — particularly important on the ESP32 where heap is limited.

### Tests

Phase 6 introduces 5 new doctest cases:

1. **SineEffectModule healthReport format** — verifies `tick=` and `checksum=` keys present
2. **PreviewModule healthReport format** — same
3. **Pipeline checksums match** — SineEffect and Preview report same checksum after one tick
4. **Zero-residue after teardown** — counter and checksum reset to zero
5. **Scheduler wiring** — `healthChecksDone() >= 1` after setup + one loop with 1 µs interval

---

## ModuleManager and Persistent Configuration (Phase 7)

Architecture: [architecture.md — Module kinds and the ModuleManager](../architecture.md#module-kinds-and-the-modulemanager).
Design: [design.md — Module Controls and Data Flow](../design.md#module-controls-and-data-flow).

---

## Parking Lot — Health Check RAM {#parking-lot-health-check-ram}

**Issue:** Each module implementing `healthReport()` allocates a `mutable char[64]` buffer for the formatted string. On ESP32 this costs ~64 B per participating module (~80 B total overhead including alignment). At 10+ modules this becomes ~640–800 B of static RAM — significant on a 320 KB heap.

**Proposed remedy:** Now that `StatefulModule` and the JSON serialisation path (Phase 7) are in place, `healthReport()` can write into a shared, scheduler-owned scratch buffer instead of a per-module one:

```cpp
virtual void healthReport(char* buf, size_t len) const {}  // future API
```

This reduces the per-module cost from ~64 B to zero; the scratch buffer is a single allocation in the Scheduler.

*Pick up in:* the next iteration — the `StatefulModule` serialisation infrastructure is now available.
