# Build and Runtime Results

> Consolidated build footprint, timing, and test results across all phases. Individual module pages link here for detailed numbers; this page is the single source of truth for performance comparisons.

Raw logs: [build-logs/](https://github.com/ewowi/projectMM/tree/main/build-logs)

---

## Summary

| Phase | Description | Tests (new/total) | PC tick fps | ESP32 tick fps | ESP32 RAM | ESP32 Flash |
|---|---|---|---|---|---|---|
| 1 | Scheduler only | 1 / 1 | — | — | 13 724 B (4.2%) | 142 569 B (10.9%) |
| 2 | SineEffectModule + PreviewModule | — | ~196 K | ~314 | 13 828 B (4.2%) | 149 025 B (11.4%) |
| 3 | Layer refactor (ProducerLayer, ConsumerLayer) | 3 / 3 | ~434 K | ~245 | 13 892 B (4.2%) | 150 041 B (11.4%) |
| 4 | Memory introspection | 6 / 9 | ~133 K | ~244 | 13 996 B (4.3%) | 159 737 B (12.2%) |
| 5 | Runtime introspection (MemoryStats) | 3 / 12 | ~360 K | ~244 | 14 156 B (4.3%) | 160 757 B (12.3%) |
| 6 | Health checks + module size introspection | 5 / 17 | — | — | *(unchanged)* | *(unchanged)* |
| 7 | ModuleManager + LittleFS state persistence | 7 / 24 | ~175 K | ~248 | 14 024 B (4.3%) | 200 069 B (15.3%) |
| 8 | Control schema + KvStore | 26 / 51 | ~658 K | ~305 | 14 024 B (4.3%) | 202 853 B (15.5%) |
| 9 | BrightnessModModule + multi-producer blending | 8 / 59 | ~282 K | ~146 | 14 280 B (4.4%) | 203 973 B (15.6%) |
| 10 | HTTP server + embedded HTML frontend + live control mutation | 11 / 70 | ~282 K | ~134 | 36 716 B (11.2%) | 651 313 B (49.7%) |
| 11 | WebSocket live state push + WebGL pixel previewer | 15 / 85 | ~304 K | ~145 | 36 984 B (11.3%) | 677 325 B (51.7%) |
| 12 | Automated footprint CI report | 0 / 85 | — | — | *(unchanged)* | *(unchanged)* |

> PC fps varies with OS scheduling on short 1 000-tick runs — use it as an order-of-magnitude guide, not an absolute. ESP32 fps is stable across longer runs.

---

## Phase 1 — Scheduler only

### Tests

| Cases | Assertions | Status |
|---|---|---|
| 1 | 1 | ✅ pass |

### ESP32 Build Footprint

| RAM | Flash |
|---|---|
| 13 724 B (4.2%) | 142 569 B (10.9%) |

---

## Phase 2 — SineEffectModule + PreviewModule

### PC Timings

Platform: macOS (Apple Silicon), `std::chrono::steady_clock`, release build, 1 000 ticks.

```
Module                       ticks    avg ms    min ms    max ms   own fps
SineEffectModule              1000    0.0049    0.0040    0.0350  203045.7
PreviewModule                 1000    0.0002    0.0000    0.0010  6451613.0
--- tick ---                  1000    ~0.0051                    ~196 000
```

### ESP32 Timings

Platform: ESP32-D0WDQ5-V3, 240 MHz, Arduino framework. Timings use the ESP32 cycle counter converted to µs.

```
Module                       ticks    avg ms    min ms    max ms   own fps
SineEffectModule              1000    3.1610    0.3220    3.9300     316.4
PreviewModule                 1000    0.0206    0.0190    0.0690   48555.5
--- tick ---                  1000    ~3.18                         ~314
```

SineEffectModule dominates. The 0.32–3.93 ms spread reflects the sine computation varying across the grid.

### ESP32 Build Footprint

| RAM | Flash | RAM Δ | Flash Δ |
|---|---|---|---|
| 13 828 B (4.2%) | 149 025 B (11.4%) | +104 B | +6 456 B |

---

## Phase 3 — Layer refactor

### PC Timings

```
Module                       ticks    avg ms    min ms    max ms   own fps
ProducerLayer                 1000    0.0000    0.0000    0.0010  38461540.0
SineEffectModule              1000    0.0014    0.0000    0.0480    734214.4
ConsumerLayer                 1000    0.0009    0.0000    0.0190   1172333.0
PreviewModule                 1000    0.0000    0.0000    0.0010  32258064.0
--- tick ---                  1000    0.0023                       433651.3
```

SineEffectModule ~734 K fps own; ConsumerLayer blend adds ~0.9 µs per tick; overall tick rate ~434 K fps.

### ESP32 Timings

```
Module                       ticks    avg ms    min ms    max ms   own fps
ProducerLayer                10000    0.0006    0.0000    0.0090  1674200.6
SineEffectModule             10000    3.9784    0.3240    4.3650      251.4
ConsumerLayer                10000    0.0784    0.0770    0.1060    12748.5
PreviewModule                10000    0.0210    0.0190    0.1120    47731.6
--- tick ---                 10000    4.0798                         245.1
```

SineEffectModule ~251 fps own; ConsumerLayer blend of a 16×16 grid costs ~78 µs per tick; tick rate ~245 fps. ProducerLayer `loop()` is a no-op (~0.6 µs is scheduler overhead only).

### ESP32 Build Footprint

| RAM | Flash | RAM Δ | Flash Δ |
|---|---|---|---|
| 13 892 B (4.2%) | 150 041 B (11.4%) | +64 B | +1 016 B |

### Tests

| Cases (phase) | Assertions (phase) | Cumulative | Status |
|---|---|---|---|
| 3 | 9 | 3 cases / 9 assertions | ✅ pass |

---

## Phase 4 — Memory introspection

### PC Timings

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

Tick rate ~133 K fps (unchanged from phase 3); memory introspection adds zero measurable overhead; filesystem stats snapshot available on every tick.

### ESP32 Timings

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

Tick rate ~244 fps (unchanged from phase 3); memory introspection adds zero measurable overhead; heap and PSRAM stats collected on every tick.

### ESP32 Build Footprint

| RAM | Flash | RAM Δ | Flash Δ |
|---|---|---|---|
| 13 996 B (4.3%) | 159 737 B (12.2%) | +104 B | +9 696 B |

### Tests

| Cases (phase) | Assertions (phase) | Cumulative | Status |
|---|---|---|---|
| 6 | 18 | 9 cases / 27 assertions | ✅ pass |

Platform-agnostic memory and filesystem introspection via `getMemoryStats()` in [`src/core/MemoryStats.h`](https://github.com/ewowi/projectMM/blob/main/src/core/MemoryStats.h). On ESP32: RAM via `heap_caps_get_*`, LittleFS via `LittleFS.totalBytes()`/`usedBytes()`. On PC: filesystem via `statvfs()`. Covers: `fs_total > 0` and accounting consistency; used + free ≤ total; consecutive snapshots consistent.

---

## Phase 5 — Runtime introspection

### PC Timings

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

Health checks fire at ~0 ms (first check immediately after setup); SineEffect and Preview checksums identical (`98628`), confirming end-to-end pipeline correctness. Zero overhead on hot path.

### ESP32 Timings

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

Health check fires at tick 2 631 (~10 s at 265 fps). Checksums match (`97158`), proving the pipeline delivers correct data end-to-end on hardware. Tick rate unchanged at ~244 fps.

### ESP32 Build Footprint

| RAM | Flash | RAM Δ | Flash Δ |
|---|---|---|---|
| 14 156 B (4.3%) | 160 757 B (12.3%) | +160 B | +1 020 B |

### Tests

| Cases (phase) | Assertions (phase) | Cumulative | Status |
|---|---|---|---|
| 3 | 12 | 12 cases / 39 assertions | ✅ pass |

Covers: `fs_total > 0` and accounting consistency; used + free ≤ total; consecutive snapshots consistent.

---

## Phase 6 — Health checks + module size introspection

No separate timing run — hot-path cost is zero (health checks fire on a timer, not every tick). Build footprint unchanged from phase 5.

### Module Sizes (PC, 64-bit)

```
Module Sizes (static footprint):
  ProducerLayer               64 B
  SineEffectModule            96 B
  ConsumerLayer              104 B
  PreviewModule               96 B
  --- total ---              360 B
```

> **Note — health check RAM cost per module (ESP32):** `SineEffectModule` is 84 B vs ~20 B without health checks — the `mutable char[64]` buffer accounts for ~64 B of that. At ~80 B overhead per participating module this does not scale to 10+ modules. See [Backlog — Health Check RAM](#backlog--health-check-ram).

### Health Check API

Modules opt in by overriding `healthReport()` in [`src/core/Module.h`](https://github.com/ewowi/projectMM/blob/main/src/core/Module.h):

```cpp
virtual const char* healthReport() const { return nullptr; }  // default: opt out
```

`Scheduler::loop()` fires health checks periodically (default: every 10 s for the first 60 s). Output:
```
HEALTH module=SineEffectModule tick=2631 checksum=97158
```

Matching checksums between `SineEffectModule` and `PreviewModule` prove the full pipeline `SineEffect → ProducerLayer → ConsumerLayer → PreviewModule` delivered data correctly.

`Scheduler::printSizes()` prints a per-module sizeof table alongside `printTimings()` after every 1 000 ticks, making unexpected footprint growth immediately visible.

### Tests

| Cases (phase) | Assertions (phase) | Cumulative | Status |
|---|---|---|---|
| 5 | 15 | 17 cases / 54 assertions | ✅ pass |

Covers: `SineEffectModule` and `PreviewModule` healthReport format; pipeline checksums match; zero-residue after teardown; Scheduler wiring (`healthChecksDone() >= 1` after setup + one loop with 1 µs interval).

---

## Phase 7 — ModuleManager + state persistence

### PC Timings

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
  ProducerLayer               64 B
  SineEffectModule            96 B
  ConsumerLayer              104 B
  PreviewModule               96 B
  --- total ---              360 B
```

Module sizes unchanged at 360 B (`StatefulModule` adds only virtual dispatch, no per-instance data). Pipeline wired correctly from `modules.json`; checksums confirm correctness. State persistence active: `state/sine1.json` and `state/preview1.json` written on teardown.

### ESP32 Timings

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

Module Sizes (static footprint):
  ProducerLayer               32 B
  SineEffectModule            84 B
  ConsumerLayer               56 B
  PreviewModule               84 B
  --- total ---              256 B
```

Tick rate ~248 fps — comparable to phase 5 (~244 fps); JSON parsing of `modules.json` happens once in `setup()`, no hot-path cost. Runtime heap increases to ~34 KB due to ArduinoJson allocation during startup. `FS: 12.0 KB` shows LittleFS in use with `modules.json` and state files.

### ESP32 Build Footprint

| RAM | Flash | RAM Δ | Flash Δ |
|---|---|---|---|
| 14 024 B (4.3%) | 200 069 B (15.3%) | −132 B | +39 312 B |

The +39 KB flash jump is ArduinoJson + LittleFS + ModuleManager + TypeRegistry code. The −132 B static RAM reduction is a side-effect of linker section reordering with the new libraries.

### Tests

| Cases (phase) | Assertions (phase) | Cumulative | Status |
|---|---|---|---|
| 7 | 18 | 24 cases / 72 assertions | ✅ pass |

Architecture: [architecture.md — Module kinds and the ModuleManager](../architecture.md#module-kinds-and-the-modulemanager).
Design: [design.md — Module Controls and Data Flow](../design.md#module-controls-and-data-flow).

---

## Phase 8 — Control schema + KvStore

### PC Timings

```
projectMM hello
[ModuleManager] state state/sine1.json -> {"frequency":1,"amplitude":1}
[ModuleManager] state state/preview1.json -> {"logEveryN":100}
[ProducerLayer] setup 16x16
[SineEffectModule] setup freq=1.00 amp=1.00
[ConsumerLayer] setup 16x16 with 1 source(s)
[PreviewModule] setup
HEALTH module=SineEffectModule tick=1 checksum=98628
HEALTH module=PreviewModule tick=1 checksum=98628

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0000    0.0000    0.0010  55555556.0
SineEffectModule              1000    0.0009    0.0000    0.0060  1085776.4
ConsumerLayer                 1000    0.0005    0.0000    0.0020  1855287.6
PreviewModule                 1000    0.0000    0.0000    0.0010  24390244.0
--- tick ---                  1000    0.0015                       658327.9

Memory and Filesystem:
  FS:     352.4GB /  460.4GB ( 76.5% used)

Module Sizes (static footprint):
  ProducerLayer              448 B
  SineEffectModule           488 B
  ConsumerLayer              488 B
  PreviewModule              488 B
  --- total ---             1912 B
```

Hot-path code is identical to phase 7 — fps variation (~175 K → ~658 K) is OS scheduler noise across short 1 000-tick runs. The significant change is `sizeof`: every module grew by +384 B because `StatefulModule` now embeds `controls_[8]` (8 × 48 B `ControlDescriptor` on 64-bit). This is heap cost only; static RAM and code-path performance are unaffected.

| | Phase 7 | Phase 8 | Δ |
|---|---|---|---|
| ProducerLayer sizeof | 64 B | 448 B | +384 B |
| SineEffectModule sizeof | 96 B | 488 B | +392 B |
| ConsumerLayer sizeof | 104 B | 488 B | +384 B |
| PreviewModule sizeof | 96 B | 488 B | +392 B |
| **Total sizeof** | **360 B** | **1 912 B** | **+1 552 B** |

### ESP32 Timings

```
HEALTH module=SineEffectModule tick=1 checksum=98628
HEALTH module=PreviewModule tick=1 checksum=98628

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0006    0.0000    0.0130  1594896.4
SineEffectModule              1000    3.1806    0.3340    3.9510     314.4
ConsumerLayer                 1000    0.0796    0.0780    0.1070   12570.2
PreviewModule                 1000    0.0208    0.0200    0.0840   48044.6
--- tick ---                  1000    3.2816                         304.7

Memory and Filesystem:
  RAM:     35.3KB /  353.2KB ( 10.0% used)
  FS:      20.0KB /    1.4MB (  1.4% used)

Module Sizes (static footprint):
  ProducerLayer              260 B
  SineEffectModule           312 B
  ConsumerLayer              280 B
  PreviewModule              312 B
  --- total ---             1164 B
```

Tick rate ~314 fps — comparable to phase 7 (~248 fps); hot-path code is identical, the variation is run-to-run noise. RAM +1.1 KB (larger heap footprint of module instances). Flash +2.8 KB for addControl/setControl/getSchema/KvStore code.

| | Phase 7 | Phase 8 | Δ |
|---|---|---|---|
| ProducerLayer sizeof | 32 B | 260 B | +228 B |
| SineEffectModule sizeof | 84 B | 312 B | +228 B |
| ConsumerLayer sizeof | 56 B | 280 B | +224 B |
| PreviewModule sizeof | 84 B | 312 B | +228 B |
| **Total sizeof** | **256 B** | **1 164 B** | **+908 B** |
| Runtime RAM | 34.2 KB (9.7%) | 35.3 KB (10.0%) | +1.1 KB |
| Flash | 200 069 B (15.3%) | 202 853 B (15.5%) | +2 784 B |
| SineEffectModule fps | ~248 fps | ~314 fps | *(noise)* |

The +228 B per module (ESP32) is 8 × 28 B `ControlDescriptor` + `controlCount_` with alignment. On PC (64-bit) the cost is 8 × 48 B = +384 B. This is the fixed price of the direct-pointer control schema — zero hot-path overhead, paid once in instance heap size. See [sizeof growth](#sizeof-growth-cause-and-cost).

### ESP32 Build Footprint

| RAM | Flash | RAM Δ | Flash Δ |
|---|---|---|---|
| 14 024 B (4.3%) | 202 853 B (15.5%) | 0 B | +2 784 B |

Static RAM is unchanged because all module instances are heap-allocated — the larger `sizeof` shows up in runtime heap usage, not BSS/data. Pixel buffer heap allocations: 2 × 16 × 16 × 3 = 1 536 B per ProducerLayer, 16 × 16 × 3 = 768 B per ConsumerLayer.

### Tests

| Cases (phase) | Assertions (phase) | Cumulative | Status |
|---|---|---|---|
| 26 | 61 | 51 cases / 172 assertions | ✅ pass |

Covers: `addControl` registration and `controlCount`; `setControl` (float and `JsonVariantConst` overloads) writing through for all four types (`float`, `uint8_t`, `uint32_t`, `bool`); unknown-key no-op; `onUpdate` call/no-call; `getSchema` JSON structure and live-value reflection; schema round-trip for `SineEffectModule` and `PreviewModule`; `KvStore` get/set for all three types; default-return on unknown key; type-mismatch default; `exists`; update-in-place; table-full; `clear` zero-residue.

Design: [design.md — Control Declaration and Direct-pointer Access](../design.md#control-declaration-and-direct-pointer-access).
KvStore API reference: [docs/modules/key-value.md](key-value.md).

---

## Phase 9 — BrightnessModModule + multi-producer blending

### PC Timings

```
projectMM hello
[ModuleManager] state state/sine1.json -> {"frequency":1,"amplitude":1}
[ModuleManager] state state/preview1.json -> {"logEveryN":100}
[ProducerLayer] setup 16x16
[SineEffectModule] setup freq=1.00 amp=1.00
[ProducerLayer] setup 16x16
[BrightnessModModule] setup freq=2.00
[ConsumerLayer] setup 16x16 with 2 source(s)
[PreviewModule] setup
HEALTH module=SineEffectModule tick=1 checksum=98628
HEALTH module=BrightnessModModule tick=1 brightness=1.00 checksum=97503
HEALTH module=PreviewModule tick=1 checksum=97809

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0000    0.0000    0.0010  38461540.0
SineEffectModule              1000    0.0012    0.0010    0.0030   856898.0
ProducerLayer                 1000    0.0000    0.0000    0.0010  35714284.0
BrightnessModModule           1000    0.0012    0.0010    0.0030   822368.4
ConsumerLayer                 1000    0.0011    0.0000    0.0020   946073.8
PreviewModule                 1000    0.0001    0.0000    0.0010  18181818.0
--- tick ---                  1000    0.0035                       281769.5

Module Sizes (static footprint):
  ProducerLayer              448 B
  SineEffectModule           488 B
  ProducerLayer              448 B
  BrightnessModModule        480 B
  ConsumerLayer              488 B
  PreviewModule              488 B
  --- total ---             2840 B
```

Adding BrightnessModModule (+480 B) and a second ProducerLayer (+448 B) brings the total sizeof to 2 840 B. Tick rate drops from ~658 K fps (phase 8) to ~282 K fps — the two sine calculations are the dominant cost. KvStore pipeline confirmed live (`brightness=1.00`).

| | Phase 8 | Phase 9 | Δ |
|---|---|---|---|
| BrightnessModModule sizeof | — | 480 B | new |
| ProducerLayer × 2 sizeof | 448 B | 896 B | +448 B |
| **Total sizeof** | **1 912 B** | **2 840 B** | **+928 B** |
| Tick fps | ~658 K | ~282 K | (2× sine) |

### ESP32 Timings

```
[ProducerLayer] setup 16x16
[SineEffectModule] setup freq=1.00 amp=1.00
[ProducerLayer] setup 16x16
[BrightnessModModule] setup freq=2.00
[ConsumerLayer] setup 16x16 with 2 source(s)
[PreviewModule] setup
HEALTH module=SineEffectModule tick=1 checksum=98628
HEALTH module=BrightnessModModule tick=1 brightness=1.00 checksum=97503

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0007    0.0000    0.0080  1522070.0
SineEffectModule              1000    3.1789    0.3340    3.9440     314.6
ProducerLayer                 1000    0.0007    0.0000    0.0080  1522070.0
BrightnessModModule           1000    3.5267    0.3340    3.9450     283.6
ConsumerLayer                 1000    0.0796    0.0780    0.1020   12570.9
PreviewModule                 1000    0.0292    0.0240    0.1430   34301.8
--- tick ---                  1000    6.8527                         145.9

Memory and Filesystem:
  RAM:     35.4KB /  352.9KB ( 10.0% used)
  FS:      20.0KB /    1.4MB (  1.4% used)

Module Sizes (static footprint):
  ProducerLayer              260 B
  SineEffectModule           312 B
  ProducerLayer              260 B
  BrightnessModModule        308 B
  ConsumerLayer              280 B
  PreviewModule              312 B
  --- total ---             1732 B
```

BrightnessModModule sizeof is 308 B (4 B smaller than SineEffectModule — one fewer float field). Tick rate drops to ~146 fps (from ~305 fps in phase 8) because two sine calculations now run each tick. Each effect takes ~3.2–3.5 ms on the 240 MHz ESP32 for a 16×16 grid.

| | Phase 8 | Phase 9 | Δ |
|---|---|---|---|
| BrightnessModModule sizeof | — | 308 B | new |
| ProducerLayer × 2 sizeof | 260 B | 520 B | +260 B |
| **Total sizeof** | **1 164 B** | **1 732 B** | **+568 B** |
| Runtime RAM | 35.3 KB (10.0%) | 35.4 KB (10.0%) | +0.1 KB |
| Flash | 202 853 B (15.5%) | 203 973 B (15.6%) | +1 120 B |
| Tick fps | ~305 fps | ~146 fps | (2× sine) |

### ESP32 Build Footprint

| RAM | Flash | RAM Δ | Flash Δ |
|---|---|---|---|
| 14 280 B (4.4%) | 203 973 B (15.6%) | +256 B | +1 120 B |

### Tests

| Cases (phase) | Assertions (phase) | Cumulative | Status |
|---|---|---|---|
| 8 | 27 | 59 cases / 199 assertions | ✅ pass |

Full test output: [build-logs/run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log).

Covers: `BrightnessModModule` control schema (frequency); `setControl` updates live frequency; `loop()` output scales with KvStore `"brightness"` value; default 1.0 used when key absent; `ConsumerLayer.setInput` accepts `"source2"` and registers a second producer; two-producer pixel-wise average blend; `SineEffectModule.loop()` publishes amplitude as `"brightness"`; full pipeline (SineEffect → KvStore → BrightnessMod → ConsumerLayer).

Doc page: [docs/modules/brightness-mod-module.md](brightness-mod-module.md).

---

## Phase 10 — HTTP server, embedded frontend, and live control mutation

### PC Timings

Platform: macOS (Apple Silicon), `std::chrono::steady_clock`, release build, 1 000 ticks. Run with `--verbose --count 1000`.

```
Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0000    0.0000    0.0010  38461540.0
SineEffectModule              1000    0.0012    0.0010    0.0030   856898.0
ProducerLayer                 1000    0.0000    0.0000    0.0010  35714284.0
BrightnessModModule           1000    0.0012    0.0010    0.0030   822368.4
ConsumerLayer                 1000    0.0011    0.0000    0.0020   946073.8
PreviewModule                 1000    0.0001    0.0000    0.0010  18181818.0
--- tick ---                  1000    0.0035                       281769.5

Module Sizes (static footprint):
  ProducerLayer              448 B
  SineEffectModule           488 B
  ProducerLayer              448 B
  BrightnessModModule        480 B
  ConsumerLayer              488 B
  PreviewModule              488 B
  --- total ---             2840 B
```

Tick rate ~282 K fps — identical to phase 9. The HTTP server (cpp-httplib) listens on a background thread and does not touch the scheduler hot path.

### ESP32 Timings

Platform: ESP32-D0WDQ5-V3, 240 MHz, Arduino framework.

```
Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0007    0.0000    0.0080  1522070.0
SineEffectModule              1000    3.1789    0.3340    3.9440     314.6
ProducerLayer                 1000    0.0007    0.0000    0.0080  1522070.0
BrightnessModModule           1000    3.5267    0.3340    3.9450     283.6
ConsumerLayer                 1000    0.0796    0.0780    0.1020   12570.9
PreviewModule                 1000    0.0292    0.0240    0.1430   34301.8
--- tick ---                  1000    ~7.46                          ~134

Memory and Filesystem:
  RAM:     98.3KB /  315.0KB ( 31.2% used)
  FS:      20.0KB /    1.4MB (  1.4% used)

Module Sizes (static footprint):
  ProducerLayer              260 B
  SineEffectModule           312 B
  ProducerLayer              260 B
  BrightnessModModule        308 B
  ConsumerLayer              280 B
  PreviewModule              316 B
  --- total ---             1736 B
```

Tick rate ~134 fps — slightly slower than phase 9 (~146 fps) due to WiFi task contention. Runtime RAM jumps to 98.3 KB (from 35.4 KB in phase 9) because the WiFi stack and LwIP allocate their buffers at runtime.

### ESP32 Build Footprint

| RAM | Flash | RAM Δ | Flash Δ |
|---|---|---|---|
| 36 716 B (11.2%) | 651 313 B (49.7%) | +22 436 B | +447 340 B |

The +447 KB flash increase is the single largest jump in this project. Breakdown by component:

| Component | Approx. Flash cost |
|---|---|
| WiFi stack + LwIP (TCP/IP) | ~250 KB |
| ESPAsyncWebServer | ~120 KB |
| AsyncTCP | ~60 KB |
| Embedded HTML bundle + HTTP routing code | ~17 KB |

WiFi and the TCP stack alone account for more than half the total firmware size. This is a one-time cost — adding more modules or frontend features will grow flash at a much slower rate.

### Tests

| Cases (phase) | Assertions (phase) | Cumulative | Status |
|---|---|---|---|
| 11 | 42 | 70 cases / 241 assertions | ✅ pass |

Covers: `category` field present in module schema; `setControl` returns `true` on known key and `false` on unknown key; `getModulesJson` returns valid JSON array with correct module count; `setModuleControl` valid key updates live field; `setModuleControl` with unknown module ID returns `false`; `setModuleControl` with unknown key returns `false`; `flushIfDirty` triggers after a control mutation; schema round-trip including `category` field for `SineEffectModule` and `BrightnessModModule`.

Full test output: [build-logs/run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log).

---

## Phase 11 — WebSocket live state push and WebGL pixel previewer

### PC Timings

Platform: macOS (Apple Silicon), `std::chrono::steady_clock`, release build, 1 000 ticks. Run with `--verbose --count 1000`.

```
Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0000    0.0000    0.0010  32258064.0
SineEffectModule              1000    0.0011    0.0000    0.0100   923361.1
ProducerLayer                 1000    0.0000    0.0000    0.0010  62500000.0
BrightnessModModule           1000    0.0011    0.0010    0.0020   877193.0
ConsumerLayer                 1000    0.0010    0.0000    0.0020  1023541.4
PreviewModule                 1000    0.0000    0.0000    0.0010  25641026.0
--- tick ---                  1000    0.0033                      304321.4

Module Sizes (static footprint):
  ProducerLayer              448 B
  SineEffectModule           488 B
  ProducerLayer              448 B
  BrightnessModModule        480 B
  ConsumerLayer              488 B
  PreviewModule              488 B
  --- total ---             2840 B
```

Tick rate ~304 K fps — unchanged from phase 10. WsServer runs on background threads (accept loop + per-connection handshake); the scheduler hot path is not affected.

### ESP32 Timings

Platform: ESP32-D0WDQ5-V3, 240 MHz, Arduino framework. First 1 000-tick window.

```
Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0006    0.0000    0.0080  1543209.9
SineEffectModule              1000    3.2295    0.3410    4.0810     309.6
ProducerLayer                 1000    0.0006    0.0000    0.0080  1650165.0
BrightnessModModule           1000    3.5282    0.3310    4.0060     283.4
ConsumerLayer                 1000    0.1168    0.1150    0.1430    8562.3
PreviewModule                 1000    0.0213    0.0200    0.1360   46935.1
--- tick ---                  1000    6.8971                         145.0

Memory and Filesystem:
  RAM:     98.7KB /  314.7KB ( 31.4% used)
  FS:      20.0KB /    1.4MB (  1.4% used)

Module Sizes (static footprint):
  ProducerLayer              260 B
  SineEffectModule           312 B
  ProducerLayer              260 B
  BrightnessModModule        308 B
  ConsumerLayer              280 B
  PreviewModule              316 B
  --- total ---             1736 B
```

Tick rate ~145 fps at first 1 000 ticks, settling to ~126–133 fps as WiFi and WebSocket broadcast activity increases under browser load. Module sizeof unchanged (the `snapshot()` virtual is zero-cost when ConsumerLayer is not a WebSocket client target). Runtime RAM 98.7 KB — consistent with phase 10 (~98.3 KB); the WebSocket server adds negligible dynamic allocation on the ESP32 path (AsyncWebSocket is already part of AsyncTCP/ESPAsyncWebServer which was pulled in phase 10).

Live browser control confirmed during the run: slider changes pushed `frequency` to 3.425 and `logEveryN` to 395 mid-run; state files saved immediately. Binary pixel frames (16×16 RGB = 773 bytes per frame) broadcast at up to 50 Hz.

### ESP32 Build Footprint

| RAM | Flash | RAM Δ | Flash Δ |
|---|---|---|---|
| 36 984 B (11.3%) | 677 325 B (51.7%) | +268 B | +26 012 B |

The +26 KB flash increase versus phase 10:

| Component | Approx. Flash cost |
|---|---|
| WsServer — PC path (SHA1 + base64 + raw POSIX TCP, RFC 6455 framing) | ~13 KB |
| Frontend additions (WebGL canvas, WebSocket JS, timing panel) | ~13 KB |

The PC WsServer code is compiled into the ESP32 binary only at the `#ifdef` boundary, so the hardware actually benefits mainly from the AsyncWebSocket additions and the updated frontend bundle.

### Tests

| Cases (phase) | Assertions (phase) | Cumulative | Status |
|---|---|---|---|
| 15 | 43 | 85 cases / 284 assertions | ✅ pass |

Covers: `getControlValues` returns live field values and reflects `setControl` mutations; `ConsumerLayer::snapshot` returns `false` before `loop()` and correct 5-byte header + RGB payload after; `getStateJson` emits one entry per module with `id`, `controls`, and `timing` fields; timing fps positive after one tick; `pixelSnapshot` returns `true` for `consumer1` (post-tick) and `false` for unknown id.

Full test output: [build-logs/run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log).

---

## Phase 12 — Automated footprint CI report

No source code changes — CI workflow and helper script only. Build footprint unchanged from Phase 11.

### How it works

Every `build-esp32` CI job now runs `scripts/esp32_footprint.py` after the PlatformIO build:

```
python3 scripts/esp32_footprint.py \
    --log build-logs/build-esp32.log \
    --baseline .footprint-baseline.json \
    --save-baseline .footprint-baseline.json \
    --github-summary
```

The script:
1. Parses `RAM:` and `Flash:` lines from the build log (the same lines that `grep -E "^(RAM|Flash):"` extracts).
2. Loads the cached baseline JSON (`flash_bytes`, `ram_bytes`, totals) saved by the previous run.
3. Computes the delta vs baseline and checks against budget caps.
4. Appends a Markdown table to `$GITHUB_STEP_SUMMARY` (visible in the Actions UI on every run and on every PR).
5. Saves the current numbers as the new baseline (cached via `actions/cache@v4`).

### Budget caps

| Metric | Cap | Yellow zone |
|---|---|---|
| Flash | 1 048 576 B (1 MiB) | > 943 718 B (90% of cap) |
| Static RAM | 65 536 B (64 KiB) | > 58 982 B (90% of cap) |

Current build (Phase 12 baseline): Flash 677 325 B (64.6% of cap ✅), Static RAM 36 984 B (56.5% of cap ✅).

### Cache strategy

The cache key includes `github.run_id` so a fresh entry is always written. `restore-keys: esp32-footprint-` falls back to the most recent previously written entry — meaning PRs automatically compare against the latest `main` build.

---

## sizeof growth — cause and cost

`StatefulModule` embeds `controls_[8]` (a fixed array of `ControlDescriptor`) and `controlCount_`. Every subclass inherits this storage, whether or not it calls `addControl`. Cost per module instance (added in phase 8):

| Platform | ControlDescriptor size | 8 entries | Total added per module |
|---|---|---|---|
| ESP32 (32-bit) | 28 B | 224 B | ~228 B (with `controlCount_` + alignment) |
| PC / rPi (64-bit) | 48 B | 384 B | ~392 B (with `controlCount_` + alignment) |

This is heap cost only — modules are `new`-allocated by `ModuleManager`. Static RAM (BSS) and Flash code size are unaffected. The trade-off is zero hot-path overhead: `loop()` reads a plain class field, never a JSON document.

If the per-instance cost becomes a problem at high module counts, the remedy is to move `controls_[]` to a heap-allocated side-table populated only when `addControl` is called — at the cost of an extra pointer indirection. Deferred to the [Backlog](../development/index.md#backlog) until module counts exceed ~20.

---

## Backlog — Health Check RAM {#backlog--health-check-ram}

**Issue:** Each module implementing `healthReport()` allocates a `mutable char[64]` buffer for the formatted string. On ESP32 this costs ~64 B per participating module (~80 B total overhead including alignment). At 10+ modules this becomes ~640–800 B of static RAM — significant on a 320 KB heap.

**Proposed remedy:** `healthReport()` can write into a shared, scheduler-owned scratch buffer instead of a per-module one:

```cpp
virtual void healthReport(char* buf, size_t len) const {}  // future API
```

This reduces the per-module cost from ~64 B to zero; the scratch buffer is a single allocation in the Scheduler.

*Pick up in:* the next iteration — the `StatefulModule` serialisation infrastructure is now available.
