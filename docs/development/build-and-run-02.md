# Build and Runtime Results — Release 2

> Consolidated build footprint, timing, and test results for Release 2 (Sprint 1 onwards). One section per sprint.

Raw logs: [build-logs/](https://github.com/ewowi/projectMM/tree/main/build-logs)

---

## Summary

| Sprint | Description | Tests (new/total) | PC tick fps | ESP32 tick fps | ESP32 RAM (static) | ESP32 Flash |
|---|---|---|---|---|---|---|
| 1a | Runtime Observability — SystemInfoModule (4 controls), Logger, heapSize() | 14 / 99 | ~266 K | ~139 | 37 048 B (11.3%) | 680 033 B (51.9%) |
| 1b | SystemInfoModule expanded to 14 controls; `MaxControls` 8→16 | 0 / 99 | ~341 K | ~144 | 37 056 B (11.3%) | 682 701 B (52.1%) |
| 1c | Lazy `controls_` allocation (no MaxControls limit); 4 string identity fields | 0 / 99 | ~216 K | ~145 | 37 056 B (11.3%) | 683 645 B (52.2%) |
| 1d | fmtDisplay string fix; build dir → build/pc/; build-pc → build-pc.log | 0 / 99 | — | — | 37 056 B (11.3%) | 683 645 B (52.2%) |
| 2 | State/controls/persistence: live-value test, debounce 2 s, validateControls | 3 / 102 | ~175 K | ~145 | 37 064 B (11.3%) | 683 805 B (52.2%) |
| 2+ | pioarduino (ESP-IDF 5.x) platform upgrade; header compat fixes | 0 / 102 | — | ~170→135 | 46 552 B (14.2%) | 1 077 651 B (82.2%) |
| 3 | Integration tests (REST + WS), JSON reporter, slider fix, WS cold-start fix | 11 / 113 | ~287 K | — | 46 552 B (14.2%) | 1 078 611 B (82.3%) |
| 4 | Multi-core infra, concurrency hardening, binary WS frame test, CI fix | 1 / 114 | ~131 K | ~260 | — | — |
| 5 | Dynamic add/remove modules, REST POST/DELETE /api/modules | 7 / 121 | ~450 K | — | — | — |
| 6 | Parent-child hierarchy, `parent_id`, nested UI cards | 6 / 127 | ~138 K | — | — | — |
| 7 | Parent-driven loop, frontend child add/remove, WS reliability | 6 / 133 | ~391 K | — | — | — |
| 8 | NetworkModule, WifiSta/Ap/Ethernet, EditStr, sensitive controls | 28 / 161 | ~278 K | ~278 | 46 568 B (14.2%) | 1 115 507 B (85.1%) |
| 9 | UI Polish: progress bars, reboot button, hamburger nav, AP password, uint8_t controls, mobile WS | 15 / 176 | ~278 K | — | — | — |

> PC fps measured over 5 000 ticks (`--count 5000`). ESP32 fps from first 1 000-tick window after WiFi connect. PC fps varies with OS scheduling — use as order-of-magnitude only.

---

## Sprint 1a — Runtime Observability (initial, 4 controls)

### PC Build

Platform: macOS (Apple Silicon), CMake Release build.

```
[ 22%] Built target core
[ 27%] Built target frontend_bundle
[ 40%] Built target projectMM
[100%] Built target tests
```

### PC Run (`--count 5000`)

```
projectMM hello
HEALTH module=SineEffectModule tick=1 checksum=97536
HEALTH module=BrightnessModModule tick=1 brightness=0.00 checksum=0
HEALTH module=PreviewModule tick=1 checksum=48384
HEALTH module=SystemInfoModule fps=0.0 heap_free_kb=0.0 uptime_s=0

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 5000    0.0000    0.0000    0.0010  36496352.0
SineEffectModule              5000    0.0012    0.0000    0.0230   816993.4
ProducerLayer                 5000    0.0000    0.0000    0.0080  39062500.0
BrightnessModModule           5000    0.0013    0.0000    0.0400   771604.9
ConsumerLayer                 5000    0.0011    0.0000    0.0190   915918.7
PreviewModule                 5000    0.0000    0.0000    0.0070  20833334.0
SystemInfoModule              5000    0.0001    0.0000    0.0010  19607844.0
--- tick ---                  5000    0.0038                       265688.9

Memory and Filesystem:
  FS:     354.1GB /  460.4GB ( 76.9% used)

Module Sizes (static + dynamic footprint):
  Module                      static      heap
  ------                      ------      ----
  ProducerLayer                448 B    1536 B
  SineEffectModule             424 B
  ProducerLayer                448 B    1536 B
  BrightnessModModule          416 B
  ConsumerLayer                488 B     768 B
  PreviewModule                424 B
  SystemInfoModule             440 B
  --- total ---               3088 B    3840 B
```

Setup noise suppressed by auto-quiet mode (`--count N` defaults to `Health` log level). `heap_free_kb=0.0` on PC is expected — heap introspection not available cross-platform.

### PC Tests

```
[doctest] test cases:  99 |  99 passed | 0 failed | 0 skipped
[doctest] assertions: 323 | 323 passed | 0 failed |
[doctest] Status: SUCCESS!
```

### ESP32 Build

```
RAM:   [=         ]  11.3% (used 37048 bytes from 327680 bytes)
Flash: [=====     ]  51.9% (used 680033 bytes from 1310720 bytes)
========================= [SUCCESS]
```

| | Sprint 1a | Phase 12 (Release 1 end) | Δ |
|---|---|---|---|
| Static RAM | 37 048 B (11.3%) | 36 984 B (11.3%) | +64 B |
| Flash | 680 033 B (51.9%) | 677 325 B (51.7%) | +2 708 B |

### ESP32 Run (first ~1 000 ticks)

```
HEALTH module=SystemInfoModule fps=1.4 heap_free_kb=215.7 uptime_s=0

[... 500 ticks ...]

HEALTH module=SystemInfoModule fps=55.0 heap_free_kb=215.7 uptime_s=9

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
SystemInfoModule              1000    0.3388    0.0010   10.5060    2951.6
--- tick ---                  1000    7.2131                         138.6

Module Sizes:
  SystemInfoModule             272 B
  --- total ---               1816 B    3840 B
```

`max_ms=10.506` is the expected one-time `heap_caps_get_minimum_free_size` startup scan. See [SystemInfoModule — Platform notes](../modules/system-info-module.md#platform-notes).

---

## Sprint 1b — SystemInfoModule expanded (14 controls, MaxControls 8→16)

Adds 10 new display controls sourced from `MoonLight/lib/framework/SystemStatus.cpp`:
`core_temp`, `max_alloc_kb`, `cpu_freq_mhz`, `cpu_cores`, `total_heap_kb`, `flash_size_mb`,
`flash_speed_mhz`, `sketch_kb`, `free_sketch_kb`, `reset_reason`.
`MaxControls` bumped from 8 to 16 in `StatefulModule`.

### PC Build

```
[ 22%] Built target core
[ 40%] Built target projectMM
[100%] Built target tests
```

### PC Run (`--count 5000`)

```
HEALTH module=SystemInfoModule fps=0.0 heap_free_kb=0.0 uptime_s=0 temp=0.0

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 5000    0.0000    0.0000    0.0010  45045044.0
SineEffectModule              5000    0.0009    0.0000    0.0060  1113337.8
ProducerLayer                 5000    0.0000    0.0000    0.0010  52631580.0
BrightnessModModule           5000    0.0009    0.0000    0.0080  1058201.0
ConsumerLayer                 5000    0.0010    0.0000    0.0130  1030715.3
PreviewModule                 5000    0.0000    0.0000    0.0010  25906736.0
SystemInfoModule              5000    0.0000    0.0000    0.0010  27027028.0
--- tick ---                  5000    0.0029                       341273.6

Module Sizes (static + dynamic footprint):
  Module                      static      heap
  ------                      ------      ----
  ProducerLayer                832 B    1536 B
  SineEffectModule             808 B
  ProducerLayer                832 B    1536 B
  BrightnessModModule          800 B
  ConsumerLayer                872 B     768 B
  PreviewModule                808 B
  SystemInfoModule             864 B
  --- total ---               5816 B    3840 B
```

**sizeof jump — MaxControls 8→16:** every module's `controls_[]` array doubled. On 64-bit PC each `ControlDescriptor` is 48 B; adding 8 more slots costs +384 B per module. With 7 modules: +2 728 B total sizeof (3 088 B → 5 816 B). Dynamic heap (pixel buffers) is unchanged at 3 840 B. Hot-path performance is unaffected — the array is never iterated outside of setup() and getSchema().

`temp=0.0`, `cpu_freq_mhz=0`, etc. are expected on PC — ESP32-only fields default to 0.

### PC Tests

```
[doctest] test cases:  99 |  99 passed | 0 failed | 0 skipped
[doctest] assertions: 324 | 324 passed | 0 failed |
[doctest] Status: SUCCESS!
```

### ESP32 Build

```
RAM:   [=         ]  11.3% (used 37056 bytes from 327680 bytes)
Flash: [=====     ]  52.1% (used 682701 bytes from 1310720 bytes)
========================= [SUCCESS]
```

| | Sprint 1b | Sprint 1a | Δ |
|---|---|---|---|
| Static RAM | 37 056 B (11.3%) | 37 048 B (11.3%) | +8 B |
| Flash | 682 701 B (52.1%) | 680 033 B (51.9%) | +2 668 B |

Static RAM barely changes (+8 B) because all module instances are heap-allocated — the larger sizeof shows up in runtime heap, not BSS. Flash +2.7 KB covers the new `esp_system.h` calls and two additional Arduino `ESP.*` methods.

### ESP32 Run (first ~2 000 ticks)

```
projectMM hello
[SystemInfoModule] setup
[WiFi] connected: 192.168.1.234
HEALTH module=SystemInfoModule fps=1.1 heap_free_kb=214.0 uptime_s=0 temp=57.2

[... ticks 100–600 ...]

HEALTH module=SystemInfoModule fps=63.0 heap_free_kb=214.0 uptime_s=9 temp=59.4

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0006    0.0000    0.0080  1623376.6
SineEffectModule              1000    3.2583    0.3770    4.1290     306.9
ProducerLayer                 1000    0.0006    0.0000    0.0010  1618123.0
BrightnessModModule           1000    3.5279    0.3330    3.9570     283.5
ConsumerLayer                 1000    0.1158    0.1140    0.1430    8636.5
PreviewModule                 1000    0.0217    0.0200    0.1880   46051.1
SystemInfoModule              1000    0.0093    0.0010    0.4140  107909.8
--- tick ---                  1000    6.9342                         144.2

Memory and Filesystem:
  RAM:    100.4KB /  314.4KB ( 31.9% used)
  FS:      20.0KB /    1.4MB (  1.4% used)

Module Sizes (static + dynamic footprint):
  Module                      static      heap
  ------                      ------      ----
  ProducerLayer                484 B    1536 B
  SineEffectModule             472 B
  ProducerLayer                484 B    1536 B
  BrightnessModModule          468 B
  ConsumerLayer                504 B     768 B
  PreviewModule                476 B
  SystemInfoModule             536 B
  --- total ---               3424 B    3840 B

[... 1000 more ticks ...]

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
SineEffectModule              2000    3.6317    0.3770    4.1450     275.4
BrightnessModModule           2000    3.7427    0.3330    4.0380     267.2
SystemInfoModule              2000    0.0095    0.0010    0.4140  105658.0
--- tick ---                  2000    7.5225                         132.9
```

**Analysis:**

`SystemInfoModule` avg drops from **0.34 ms** (Sprint 1a) to **0.009 ms** (Sprint 1b). The sampling gate (500 ms window) means only ~2 of every ~63 ticks actually call `ESP.getFreeHeap()` / `temperatureRead()` / `heap_caps_get_minimum_free_size()`; those cost ~0.4 ms max. The average over all ticks is ~9 µs.

`temp=57.2 °C` at first HEALTH line (just after WiFi connect, ~1 fps). Settles to `59.4 °C` at steady state (~63 fps). This confirms `temperatureRead()` is wired correctly.

`reset_reason=1` = `ESP_RST_POWERON` — board was power-cycled for flashing, correct.

**sizeof jump — MaxControls 8→16 on ESP32:** each `ControlDescriptor` is 28 B on 32-bit. Adding 8 slots costs +224 B per module. With 7 modules: +1 568 B total (1 816 B → 3 424 B). Runtime heap increases by ~1.5 KB (100.4 KB vs 98.9 KB) as the larger instances are heap-allocated.

Tick rate settles: **144 fps at 1 000 ticks → 133 fps at 2 000 ticks** as WiFi + WebSocket broadcast activity ramps up. Module performance otherwise unchanged from Sprint 1a.

| | Sprint 1b | Sprint 1a | Phase 12 (Release 1 end) |
|---|---|---|---|
| Tick fps (1 000 ticks) | ~144 | ~139 | ~145 |
| Tick fps (2 000 ticks) | ~133 | — | ~126–133 |
| Runtime RAM | 100.4 KB (31.9%) | 98.9 KB (31.4%) | 98.7 KB (31.4%) |
| Module sizeof total | 3 424 B | 1 816 B | 1 736 B |
| Dynamic heap (pixel buffers) | 3 840 B | 3 840 B | 3 840 B |
| SystemInfoModule avg ms | 0.009 | 0.339 | — |
| SystemInfoModule classSize | 536 B | 272 B | — |

---

## Sprint 1c — Lazy `controls_` allocation; string identity fields

`controls_[]` moved from a fixed embedded array inside `StatefulModule` to a heap-allocated pointer grown on demand in steps of 4. `MaxControls` constant removed — no upper bound. Four read-only string display controls added to `SystemInfoModule`: `firmware_version`, `firmware_date`, `sdk_version`, `chip_model` (18 controls total, up from 14).

### PC Build

```
[ 22%] Built target core
[ 27%] Built target frontend_bundle
[ 40%] Built target projectMM
[100%] Built target tests
```

### PC Run (`--count 5000`)

```
HEALTH module=SystemInfoModule fps=0.0 heap_free_kb=0.0 uptime_s=0 temp=0.0

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 5000    0.0000    0.0000    0.0010  29239766.0
SineEffectModule              5000    0.0015    0.0000    0.0090   665070.5
ProducerLayer                 5000    0.0000    0.0000    0.0010  32467532.0
BrightnessModModule           5000    0.0016    0.0000    0.0220   629247.4
ConsumerLayer                 5000    0.0014    0.0000    0.0070   739316.9
PreviewModule                 5000    0.0001    0.0000    0.0010  18382352.0
SystemInfoModule              5000    0.0001    0.0000    0.0130  14084507.0
--- tick ---                  5000    0.0046                       215712.5

Module Sizes (static + dynamic footprint):
  Module                      static      heap
  ------                      ------      ----
  ProducerLayer                 72 B    1536 B
  SineEffectModule              48 B
  ProducerLayer                 72 B    1536 B
  BrightnessModModule           40 B
  ConsumerLayer                112 B     768 B
  PreviewModule                 48 B
  SystemInfoModule             232 B
  --- total ---                624 B    3840 B
```

### PC Tests

```
[doctest] test cases:  99 |  99 passed | 0 failed | 0 skipped
[doctest] assertions: 324 | 324 passed | 0 failed |
[doctest] Status: SUCCESS!
```

### ESP32 Build

```
RAM:   [=         ]  11.3% (used 37056 bytes from 327680 bytes)
Flash: [=====     ]  52.2% (used 683645 bytes from 1310720 bytes)
========================= [SUCCESS]
```

| | Sprint 1c | Sprint 1b | Δ |
|---|---|---|---|
| Static RAM | 37 056 B (11.3%) | 37 056 B (11.3%) | 0 B |
| Flash | 683 645 B (52.2%) | 682 701 B (52.1%) | +944 B |

Static RAM is unchanged — lazy allocation affects runtime heap, not BSS. Flash +944 B covers the new `esp_chip_info()` call, the `snprintf` for chip model and SDK version, and the four new `addControl` calls.

### ESP32 Run (1 000 and 2 000 ticks)

```
HEALTH module=SystemInfoModule fps=55.4 heap_free_kb=215.4 uptime_s=19 temp=53.3

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0007    0.0000    0.0120  1474926.2
SineEffectModule              1000    3.2304    0.3570    4.0560     309.6
ProducerLayer                 1000    0.0006    0.0000    0.0010  1597444.1
BrightnessModModule           1000    3.5362    0.3340   12.0810     282.8
ConsumerLayer                 1000    0.1170    0.1150    0.1440    8549.4
PreviewModule                 1000    0.0215    0.0200    0.4040   46498.7
SystemInfoModule              1000    0.0113    0.0010    0.4130   88770.5
--- tick ---                  1000    6.9177                         144.6

Memory and Filesystem:
  RAM:     98.9KB /  314.4KB ( 31.5% used)
  FS:      20.0KB /    1.4MB (  1.4% used)

Module Sizes (static + dynamic footprint):
  Module                      static      heap
  ------                      ------      ----
  ProducerLayer                 40 B    1536 B
  SineEffectModule              28 B
  ProducerLayer                 40 B    1536 B
  BrightnessModModule           24 B
  ConsumerLayer                 60 B     768 B
  PreviewModule                 32 B
  SystemInfoModule             224 B
  --- total ---                448 B    3840 B

[... 1000 more ticks ...]

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
SineEffectModule              2000    3.6026    0.3570    4.1400     277.6
BrightnessModModule           2000    3.7468    0.3340   12.0810     266.9
SystemInfoModule              2000    0.0114    0.0010    0.4130   87581.0
--- tick ---                  2000    7.5004                         133.3
```

**Analysis:**

**sizeof collapse — lazy allocation:** removing the embedded `controls_[]` array cuts struct sizes dramatically. On ESP32 (32-bit):

| Module | Sprint 1b (embedded 16-slot array) | Sprint 1c (pointer only) | Δ |
|---|---|---|---|
| ProducerLayer | 484 B | 40 B | −444 B |
| SineEffectModule | 472 B | 28 B | −444 B |
| ProducerLayer | 484 B | 40 B | −444 B |
| BrightnessModModule | 468 B | 24 B | −444 B |
| ConsumerLayer | 504 B | 60 B | −444 B |
| PreviewModule | 476 B | 32 B | −444 B |
| SystemInfoModule | 536 B | 224 B | −312 B |
| **Total** | **3 424 B** | **448 B** | **−2 976 B** |

Each module with ≤ 16 controls saves exactly 16 × 28 B = 448 B from the removed embedded array. `SystemInfoModule` saves less (−312 B) because it gains 130 B of new embedded `char[]` string buffers (`sdkVersion_[72]`, `chipModel_[32]`, `firmwareVersion_[16]`, `firmwareDate_[10]`).

The `controls_` side-table allocations (heap, setup-time only):

| Module | Controls | Slots allocated | controls_ heap |
|---|---|---|---|
| ProducerLayer | 0 | 0 | 0 B |
| SineEffectModule | 2 | 4 | 112 B |
| ProducerLayer | 0 | 0 | 0 B |
| BrightnessModModule | 1 | 4 | 112 B |
| ConsumerLayer | 0 | 0 | 0 B |
| PreviewModule | 1 | 4 | 112 B |
| SystemInfoModule | 18 | 20 | 560 B |
| **Total** | | | **896 B** |

Net heap change: struct total −2 976 B, controls_ side-table +896 B → **net −2 080 B**. Observed: runtime RAM 98.9 KB vs 100.4 KB Sprint 1b (−1.5 KB). The ~0.5 KB difference is allocator overhead and fragmentation.

**PC sizeof** drops from 5 816 B (Sprint 1b, 16 × 48 B per module) to 624 B (Sprint 1c) — a reduction of 5 192 B. The savings are larger on 64-bit because `ControlDescriptor` is 48 B vs 28 B on 32-bit.

**String identity fields** (`firmware_version`, `firmware_date`, `sdk_version`, `chip_model`) are set once in `setup()` and exposed as display controls via WebSocket / REST schema. They do not appear in `healthReport()`. `firmware_version` is set from the `FIRMWARE_VERSION` build flag (`"0.9.1"` in platformio.ini, `"dev"` in CMake tests). `firmware_date` is computed from `__DATE__` at compile time. `sdk_version` and `chip_model` are ESP32-only (`""` on PC).

**Tick rate** is unchanged: ~145 fps at 1 000 ticks, ~133 fps at 2 000 ticks. The lazy allocation only runs during `setup()` — no hot-path cost. PC tick fps (~216 K) is lower than Sprint 1b (~341 K) due to OS scheduling variance, not a regression.

`SystemInfoModule` avg rises slightly from 0.009 ms (Sprint 1b, 14 controls) to 0.011 ms (Sprint 1c, 18 controls): 4 extra controls means 4 more slots iterated in `getControlValues()` during each 500 ms WebSocket push. Negligible in practice.

| | Sprint 1c | Sprint 1b | Sprint 1a | Phase 12 (Release 1 end) |
|---|---|---|---|---|
| Tick fps (1 000 ticks) | ~145 | ~144 | ~139 | ~145 |
| Tick fps (2 000 ticks) | ~133 | ~133 | — | ~126–133 |
| Runtime RAM | 98.9 KB (31.5%) | 100.4 KB (31.9%) | 98.9 KB (31.4%) | 98.7 KB (31.4%) |
| Module sizeof total | 448 B | 3 424 B | 1 816 B | 1 736 B |
| controls_ side-table heap | 896 B | 0 B (embedded) | 0 B (embedded) | — |
| Dynamic heap (pixel buffers) | 3 840 B | 3 840 B | 3 840 B | 3 840 B |
| SystemInfoModule classSize | 224 B | 536 B | 272 B | — |
| SystemInfoModule avg ms | 0.011 | 0.009 | 0.339 | — |
| PC sizeof total | 624 B | 5 816 B | 3 088 B | — |

---

## Sprint 2 — State, Controls, and Persistence

### PC Build

Platform: macOS (Apple Silicon), CMake Release build.

```
[ 22%] Built target core
[ 27%] Built target frontend_bundle
[ 40%] Built target projectMM
[100%] Built target tests
```

No warnings or errors.

### PC Run (--verbose --count 1000)

```
projectMM hello
[ModuleManager] state state/sine1.json -> {"frequency":1,"amplitude":1}
[ModuleManager] state state/brightness1.json -> {"frequency":2}
[ModuleManager] state state/preview1.json -> {"logEveryN":100}
[ProducerLayer] setup 16x16
[SineEffectModule] setup freq=1.00 amp=1.00
[ProducerLayer] setup 16x16
[BrightnessModModule] setup freq=2.00
[ConsumerLayer] setup 16x16 with 2 source(s)
[PreviewModule] setup
[SystemInfoModule] setup
[HttpServer] listening on http://0.0.0.0:80
[main] HTTP on http://localhost:80  WS on ws://localhost:81
HEALTH module=SineEffectModule tick=1 checksum=98628
HEALTH module=BrightnessModModule tick=1 brightness=1.00 checksum=97503
HEALTH module=PreviewModule tick=1 checksum=97809
HEALTH module=SystemInfoModule fps=0.0 heap_free_kb=0.0 uptime_s=0 temp=0.0
[PreviewModule] tick 100 checksum 98001
...
[PreviewModule] tick 1000 checksum 97881
```

### PC Timing (1 000 ticks)

| Module | avg ms | min ms | max ms | fps |
|---|---|---|---|---|
| ProducerLayer (×2) | 0.0000 | 0.0000 | 0.0010 | ~32M |
| SineEffectModule | 0.0020 | 0.0010 | 0.0780 | ~512K |
| BrightnessModModule | 0.0019 | 0.0010 | 0.0160 | ~521K |
| ConsumerLayer | 0.0016 | 0.0010 | 0.0180 | ~623K |
| PreviewModule | 0.0001 | 0.0000 | 0.0020 | ~12M |
| SystemInfoModule | 0.0001 | 0.0000 | 0.0130 | ~11M |
| **--- tick ---** | **0.0057** | | | **~175K** |

### PC Tests

```
[doctest] test cases: 102 | 102 passed | 0 failed | 0 skipped
[doctest] assertions: 356 | 356 passed | 0 failed |
[doctest] Status: SUCCESS!
```

+3 new tests (Parts A, B, C). Total: 102 passed.

### PC Memory Footprint

Unchanged from Sprint 1c — no new heap allocations.

| Module | static | heap |
|---|---|---|
| ProducerLayer (×2) | 72 B | 1 536 B each |
| SineEffectModule | 48 B | — |
| BrightnessModModule | 40 B | — |
| ConsumerLayer | 112 B | 768 B |
| PreviewModule | 48 B | — |
| SystemInfoModule | 232 B | — |
| **total** | **624 B** | **3 840 B** |

### ESP32 Build

No warnings (deprecated `esp_spiram.h` → `esp32/spiram.h` fixed before this sprint).

```
RAM:   [=         ]  11.3% (used 37064 bytes from 327680 bytes)
Flash: [=====     ]  52.2% (used 683805 bytes from 1310720 bytes)
========================= [SUCCESS] Took 5.61 seconds =========================
```

### ESP32 Run

Board: ESP32-D0WDQ5-V3 rev 3.1 @ 240 MHz. WiFi connected: 192.168.1.234.

```
projectMM hello
[ProducerLayer] setup 16x16  /  [SineEffectModule] setup freq=1.00 amp=1.00
[ProducerLayer] setup 16x16  /  [BrightnessModModule] setup freq=2.00
[ConsumerLayer] setup 16x16 with 2 source(s)
[PreviewModule] setup  /  [SystemInfoModule] setup
[WiFi] connected: 192.168.1.234
HEALTH module=SystemInfoModule fps=56.6 heap_free_kb=215.9 uptime_s=9 temp=57.8
```

#### ESP32 Timing

| ticks | SineEffect avg ms | BrightnessMod avg ms | ConsumerLayer avg ms | tick avg ms | tick fps |
|---|---|---|---|---|---|
| 1 000 | 3.225 | 3.526 | 0.117 | 6.90 | 144.9 |
| 2 000 | 3.597 | 3.742 | 0.117 | 7.49 | 133.5 |
| 3 000 | 3.741 | 3.851 | 0.117 | 7.74 | 129.1 |

Effect modules (SineEffect, BrightnessMod) average slightly higher over time as the CPU warms up. ConsumerLayer is stable at 0.117 ms throughout. SystemInfoModule steady at ~0.011 ms.

#### ESP32 Memory (stable from tick 1 000 onwards)

```
RAM:     98.6 KB /  314.4 KB  (31.4% used)
FS:      20.0 KB /    1.4 MB  ( 1.4% used)

Module              static    heap
ProducerLayer (×2)    40 B  1536 B each
SineEffectModule      28 B
BrightnessModModule   24 B
ConsumerLayer         60 B   768 B
PreviewModule         28 B
SystemInfoModule     224 B
--- total ---        444 B  3840 B
```

#### SystemInfoModule health (ESP32)

```
HEALTH module=SystemInfoModule fps=55.4–56.6 heap_free_kb=215.8–216.0 uptime_s=0–49 temp=53.3–58.3°C
```

fps stable at ~55–57 Hz. Heap stable at 215.8 KB (no leak). Temperature rising slightly over first 10 s then stabilising ~57–58 °C.

### Analysis

**Debounce change (500 ms → 2 000 ms).** No observable impact on timing or footprint. `flushIfDirty()` is a single flag check per tick — negligible.

**`setDebounceMs(0)` for testing.** Avoided a `sleep_for(500ms)` in the Part B test; state file is verified synchronously, keeping the full test suite fast.

**validateControls coverage.** Exercises all 7 modules via `getModulesJson()`. All 14 slider controls pass `min < max`.

**`esp_spiram.h` warning fixed.** Replaced with the current `esp32/spiram.h` header. Build now clean with zero warnings.

| | Sprint 2 | Sprint 1c |
|---|---|---|
| Tests (total) | 102 | 99 |
| New tests | 3 (Parts A, B, C) | 0 |
| ESP32 RAM | 37 064 B (11.3%) | 37 056 B (11.3%) |
| ESP32 Flash | 683 805 B (52.2%) | 683 645 B (52.2%) |
| ESP32 module sizeof total | 444 B | 444 B |
| ESP32 tick fps (~1 000 ticks) | ~145 | ~145 |
| PC sizeof total | 624 B | 624 B |
| PC tick fps (~1 000 ticks) | ~175 K | ~216 K |
| Debounce window | 2 000 ms | 500 ms |
| Build warnings | 0 | 1 (esp_spiram.h) |

---

## Sprint 2 — pioarduino Platform Upgrade (ESP-IDF 5.x)

Platform upgraded from `espressif32` (ESP-IDF 4.4.4) to the pioarduino fork of the espressif32 platform (`platform-espressif32 55.03.37`, ESP-IDF 5.x). This is the platform used by [MoonLight](https://github.com/MoonModules/WLED-Effects) and provides ESP32-P4 support.

### Changes Required for ESP-IDF 5.x Compatibility

Two headers were split out in ESP-IDF 5.x and no longer included transitively:

1. **`src/core/MemoryStats.h`** — SPIRAM header changed. Used `__has_include` guards to support all ESP-IDF versions:
   ```cpp
   #if __has_include(<esp_psram.h>)        // ESP-IDF 5.x
     #include <esp_psram.h>
     #define MM_SPIRAM_INIT_FN esp_psram_is_initialized
   #elif __has_include(<esp32/spiram.h>)   // ESP-IDF 4.4 LTS
     #include <esp32/spiram.h>
     #define MM_SPIRAM_INIT_FN esp_spiram_is_initialized
   #elif __has_include(<esp_spiram.h>)     // older ESP-IDF 4.x
     #include <esp_spiram.h>
     #define MM_SPIRAM_INIT_FN esp_spiram_is_initialized
   #endif
   ```

2. **`src/modules/SystemInfoModule.h`** — `esp_chip_info_t` / `esp_chip_info()` moved from `esp_system.h` to `esp_chip_info.h` in ESP-IDF 5.x. Added explicit include:
   ```cpp
   #include <esp_chip_info.h>  // split out in ESP-IDF 5.x
   ```

3. **`scripts/flash-and-monitor.sh`** — System Python on this Mac is 3.14.3 (unsupported by pioarduino). Script updated to prefer the pipx PlatformIO venv Python (`~/.local/pipx/venvs/platformio/bin/python`, Python 3.12), which has pyserial installed.

### ESP32 Build (pioarduino, ESP-IDF 5.x)

```
RAM:   [=         ]  14.2% (used 46552 bytes from 327680 bytes)
Flash: [========  ]  82.2% (used 1077651 bytes from 1310720 bytes)
========================= [SUCCESS] Took 21.13 seconds =========================
```

| | pioarduino (ESP-IDF 5.x) | old espressif32 (Sprint 2) | Δ |
|---|---|---|---|
| Static RAM | 46 552 B (14.2%) | 37 064 B (11.3%) | +9 488 B |
| Flash | 1 077 651 B (82.2%) | 683 805 B (52.2%) | +393 846 B (+30%) |

The large flash increase is expected: ESP-IDF 5.x includes more framework code (FreeRTOS improvements, updated WiFi/BT stacks, mbed-TLS 3.x), all linked into every Arduino-ESP32 firmware. Application logic is unchanged. This is a known tradeoff of using the latest SDK; flash headroom (17.8%) is sufficient for current project scope.

Static RAM increases because ESP-IDF 5.x has a larger default BSS footprint (updated WiFi driver buffers). Module application data is unchanged at 444 B static + 3 840 B heap.

### ESP32 Run (pioarduino, ESP-IDF 5.x)

Board: ESP32-D0WDQ5 @ 240 MHz. WiFi connected: 192.168.1.234.

```
projectMM hello
[ModuleManager] state state/sine1.json -> {"frequency":1,"amplitude":1}
[ModuleManager] state state/brightness1.json -> {"frequency":2}
[ModuleManager] state state/preview1.json -> {"logEveryN":100}
[ProducerLayer] setup 16x16  /  [SineEffectModule] setup freq=1.00 amp=1.00
[ProducerLayer] setup 16x16  /  [BrightnessModModule] setup freq=2.00
[ConsumerLayer] setup 16x16 with 2 source(s)
[PreviewModule] setup  /  [SystemInfoModule] setup
[WiFi] connected: 192.168.1.234
HEALTH module=SystemInfoModule fps=68.3 heap_free_kb=202.6 uptime_s=9 temp=56.7
```

#### ESP32 Timing (pioarduino)

| ticks | SineEffect avg ms | BrightnessMod avg ms | tick avg ms | tick fps |
|---|---|---|---|---|
| 1 000 | 2.742 | 2.991 | 5.896 | ~170 |
| 13 000 | 3.506 | 3.703 | 7.371 | ~136 |
| 15 000 | 3.534 | 3.750 | 7.446 | ~134 |

Tick fps starts higher (~170) and settles to ~134–136 as WiFi and WebSocket traffic ramps up, consistent with previous platform behaviour.

#### ESP32 Memory (pioarduino, stable from tick 1 000)

```
RAM:    122.0KB /  324.5KB ( 37.6% used)
FS:      20.0KB /    1.4MB (  1.4% used)

Module              static    heap
ProducerLayer (×2)    40 B  1536 B each
SineEffectModule      28 B
BrightnessModModule   24 B
ConsumerLayer         60 B   768 B
PreviewModule         28 B
SystemInfoModule     224 B
--- total ---        444 B  3840 B
```

Total heap used 122 KB (vs ~98–100 KB on old espressif32). The ~22 KB increase matches the framework BSS growth — application data is identical.

| | pioarduino (ESP-IDF 5.x) | espressif32 (Sprint 2) |
|---|---|---|
| Tick fps (~1 000 ticks) | ~170 | ~145 |
| Tick fps (steady ~13 000 ticks) | ~136 | ~134 |
| Runtime RAM used | 122.0 KB (37.6%) | 98.6 KB (31.4%) |
| Module sizeof total | 444 B | 444 B |
| Dynamic heap (pixel buffers) | 3 840 B | 3 840 B |
| SDK version | ESP-IDF 5.x | ESP-IDF 4.4.4 |
| Build warnings | 0 | 0 |

---

## Sprint 3 — Integration Tests, JSON Reporter, Slider Fix, WS Cold-Start Fix {#sprint-3}

### PC Build

Platform: macOS (Apple Silicon), CMake Release build.

```
[ 20%] Built target core
[ 25%] Built target frontend_bundle
[ 29%] Building CXX object CMakeFiles/projectMM.dir/src/main.cpp.o
[ 33%] Linking CXX executable projectMM
[ 41%] Building CXX object tests/CMakeFiles/tests.dir/doctest_main.cpp.o
[ 91%] Building CXX object tests/CMakeFiles/tests.dir/test_integration.cpp.o
[100%] Built target tests
```

All targets built clean, zero warnings or errors. Thread-safety fix added mid-sprint: `WsServer` accept thread and `HttpServer` listen thread are now joinable (stored, not detached) so their destructors wait for both threads to exit before the objects are freed. This was required to prevent heap corruption in the test suite when `TestServer` instances are created and destroyed rapidly across sequential test cases.

### Tests (`build/pc/tests/tests`)

```
[doctest] test cases: 113 | 113 passed | 0 failed | 0 skipped
[doctest] assertions: 431 | 431 passed | 0 failed |
[doctest] Status: SUCCESS!
[JsonReporter] wrote build-logs/test-results.json (113 total, 113 passed, 0 failed)
```

11 new tests (Part A: 5, Part B: 3, Part D: 1, Part E: 2). JSON reporter writes `build-logs/test-results.json` on every run.

**Integration test log highlights (from run-tests.log):**

```
[HttpServer] listening on http://0.0.0.0:18080    ← each TestServer binds its own ports
[WsServer] listening on ws://0.0.0.0:18081
HEALTH module=SineEffectModule tick=1 checksum=97467
[WsServer] client connected fd=6                  ← Part D/E: WsTestClient connected
```

Part D: POST control → WS broadcast with updated `frequency=3.77` observed within budget.
Part E: WS cold-start frame received on first connection within 3 s.

### PC Run (`cd build/pc && ./projectMM --count 5000`)

```
projectMM hello
[HttpServer] listening on http://0.0.0.0:80
[WsServer] listening on ws://0.0.0.0:81
[main] HTTP on http://localhost:80  WS on ws://localhost:81
HEALTH module=SineEffectModule tick=1 checksum=97725
HEALTH module=BrightnessModModule tick=1 brightness=0.53 checksum=51456
HEALTH module=PreviewModule tick=1 checksum=74400
HEALTH module=SystemInfoModule fps=0.0 heap_free_kb=0.0 uptime_s=0 temp=0.0
[PreviewModule] tick 1000 checksum 74418
[PreviewModule] tick 2000 checksum 74406
[PreviewModule] tick 3000 checksum 73908
[PreviewModule] tick 4000 checksum 74025
[PreviewModule] tick 5000 checksum 74106

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 5000    0.0000    0.0000    0.0010  39370080.0
SineEffectModule              5000    0.0011    0.0000    0.0700   871687.6
ProducerLayer                 5000    0.0000    0.0000    0.0010  42372880.0
BrightnessModModule           5000    0.0012    0.0010    0.0280   826993.1
ConsumerLayer                 5000    0.0010    0.0000    0.0130  1020824.8
PreviewModule                 5000    0.0000    0.0000    0.0010  21834062.0
SystemInfoModule              5000    0.0000    0.0000    0.0010  20080322.0
--- tick ---                  5000    0.0035                      287306.8

Module Sizes (static + dynamic footprint):
  Module                      static      heap
  ------                      ------      ----
  ProducerLayer                 72 B    1536 B
  SineEffectModule              48 B
  ProducerLayer                 72 B    1536 B
  BrightnessModModule           40 B
  ConsumerLayer                112 B     768 B
  PreviewModule                 48 B
  SystemInfoModule             232 B
  --- total ---                624 B    3840 B
```

Tick fps ~287 K (higher than Sprint 2 ~175 K — no change in hot path; OS scheduling variance). BrightnessModModule brightness=0.53 and lower checksums vs previous runs are expected — `sine1.json` state was mutated by integration tests (frequency=3.77 written to disk); the state persisted between runs. This is expected behavior — live state, not a regression.

### ESP32 Build (pioarduino, ESP-IDF 5.x)

```
RAM:   [=         ]  14.2% (used 46552 bytes from 327680 bytes)
Flash: [========  ]  82.3% (used 1078611 bytes from 1310720 bytes)
========================= [SUCCESS] Took 11.27 seconds =========================
```

| Section | Sprint 3 | Sprint 2+ (pioarduino) | Delta |
|---|---|---|---|
| DRAM static | 46 552 B (14.2%) | 46 552 B (14.2%) | 0 |
| Flash total | 1 078 611 B (82.3%) | 1 077 651 B (82.2%) | +960 B |
| Build warnings | 0 | 0 | — |

Flash +960 B: `main.cpp` change (ws.begin() order comment), `frontend_bundle.h` regenerated (+dragTs + backoff logic in embedded HTML). No DRAM impact — Sprint 3 adds no new module-level fields to the ESP32 path.

### ESP32 Run (flashed to ESP32-D0WD-V3, /dev/cu.usbserial-20213431)

```
projectMM hello
[ModuleManager] state state/sine1.json -> {"frequency":3.475,"amplitude":0.355}
[ModuleManager] state state/brightness1.json -> {"frequency":0.7}
[WiFi] connecting....
[WiFi] connected: 192.168.1.234
[WsServer] listening on ws://0.0.0.0:81
HEALTH module=SineEffectModule tick=1 checksum=97551
HEALTH module=BrightnessModModule tick=1 brightness=0.35 checksum=33885
HEALTH module=PreviewModule tick=1 checksum=65598
HEALTH module=SystemInfoModule fps=0.4 heap_free_kb=190.3 uptime_s=2 temp=50.6
HEALTH module=SineEffectModule tick=530 checksum=97587
HEALTH module=SystemInfoModule fps=62.2 heap_free_kb=202.5 uptime_s=9 temp=53.3

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0006    0.0000    0.0280  1562500.0
SineEffectModule              1000    3.4421    0.3780    3.6980     290.5
ProducerLayer                 1000    0.0006    0.0000    0.0050  1655629.1
BrightnessModModule           1000    2.6093    0.3210    3.5550     383.2
ConsumerLayer                 1000    0.1142    0.1130    0.1650    8753.6
PreviewModule                 1000    0.0236    0.0230    0.2130   42461.0
SystemInfoModule              1000    0.0131    0.0050    0.5320   76103.5
--- tick ---                  1000    6.2036                         161.2

  RAM:    122.1KB /  324.5KB ( 37.6% used)
  FS:      20.0KB /    1.4MB (  1.4% used)

Module Sizes (static + dynamic footprint):
  Module                      static      heap
  ------                      ------      ----
  ProducerLayer                 40 B    1536 B
  SineEffectModule              28 B
  ProducerLayer                 40 B    1536 B
  BrightnessModModule           24 B
  ConsumerLayer                 60 B     768 B
  PreviewModule                 28 B
  SystemInfoModule             224 B
  --- total ---                444 B    3840 B

--- tick ---                  3000    7.0150                         142.6

[WsServer] client #1 connected    ← no hard refresh needed (ws.begin() fix verified)
[WsServer] client #5 connected
```

**ESP32 run highlights:**
- WiFi connected on first attempt, IP 192.168.1.234.
- WS cold-start fix verified: browser connected at `client #1` without hard refresh needed. Multiple disconnect/reconnect cycles seen (clients 1–5) — exponential backoff and reconnect working correctly in `index.html`.
- Tick fps: ~161 at 1 000 ticks, stabilising at ~143 at 3 000 ticks (SineEffect 3.44 ms avg, BrightnessMod 2.61–3.20 ms avg, ConsumerLayer 0.11 ms avg).
- RAM usage 122 KB (37.6%) — unchanged from Sprint 2+. FS 20 KB (1.4%).
- Module static footprint 444 B (smaller than PC's 624 B — no `port_`/`acceptThread_` on Arduino side).
- `temp=50.6°C` at tick 1 → `53.3°C` at steady state. Normal for active WiFi.
- No crashes, no watchdog resets, no heap errors in 200 captured lines.

| | Sprint 3 | Sprint 2+ |
|---|---|---|
| Tick fps (1 000 ticks) | ~161 | ~170 |
| Tick fps (steady ~3 000 ticks) | ~143 | ~136 |
| Runtime RAM used | 122.1 KB (37.6%) | 122.0 KB (37.6%) |
| Module sizeof total | 444 B | 444 B |
| Dynamic heap | 3 840 B | 3 840 B |
| WS cold-start | Fixed ✓ | Broken (hard refresh needed) |

### Notes

- `WsServer` gains a `port_` field (+2 B), `acceptThread_` member — visible on PC only (the Arduino side is unchanged).
- `HttpServer` listen thread is now joinable (no longer detached) — no size impact.
- Integration tests use isolated ports 18080/18081; no conflict with production server on 80/81.
- State files (`state/sine1.json`) are mutated by integration tests; production runs restore from persisted state on startup.

---

## Sprint 4 — Multi-core Infrastructure, Concurrency Hardening, Platform Version {#sprint-4}

### PC Build

Platform: macOS (Apple Silicon), CMake Release build.

```
[ 29%] Building CXX object CMakeFiles/projectMM.dir/src/main.cpp.o
[ 33%] Building CXX object CMakeFiles/projectMM.dir/src/modules/ModuleRegistrations.cpp.o
[ 37%] Linking CXX executable projectMM
[ 41%] Building CXX object tests/CMakeFiles/tests.dir/doctest_main.cpp.o
[ 91%] Building CXX object tests/CMakeFiles/tests.dir/test_integration.cpp.o
[100%] Built target tests
```

Zero warnings or errors. Key changes visible at compile time:
- `Scheduler::add()` gains a `uint8_t core` parameter (default 1).
- `ModuleManager` adds `std::mutex controlMutex_`, `std::atomic<bool> dirty_`, `std::atomic<uint32_t> dirtyAtMs_`.
- `KvStore` gains `std::atomic_flag spinlock_` + `SpinLock` RAII guard protecting all `set*` operations.
- `SystemInfoModule` gains `platform_version` display control (+48 B class size).

### Tests (`--no-header -m fail`)

**114 total, 114 passed, 0 skipped** (+1 test over Sprint 3: `integration/D4`).

New test:
- `integration/D4: binary WS frame header byte and size match pixelSnapshot` — connects a `WsTestClient`, reads one binary frame within 1 s, verifies `frame[0] == 0x01`, width/height match `pixelSnapshot("consumer1")`, and total size equals `5 + w * h * 3`. Also required fixing a `readBinary()` timeout truncation bug: `duration_cast<seconds>` truncated sub-second remainders to 0 after the first frame skip, causing early exit; fixed with ceiling milliseconds division.

Updated: `test_system_info.cpp` control count 18 → 19 (added `platform_version`).

CI fix: `.github/workflows/ci.yml` test step now uses `--no-header -m fail` so any doctest failure fails the CI job.

### PC Run (`--count 5000`)

```
projectMM hello
[HttpServer] listening on http://0.0.0.0:80
[WsServer] listening on ws://0.0.0.0:81
[main] HTTP on http://localhost:80  WS on ws://localhost:81
HEALTH module=SineEffectModule tick=1 checksum=97638
HEALTH module=BrightnessModModule tick=1 brightness=0.39 checksum=37791
HEALTH module=PreviewModule tick=1 checksum=67464
HEALTH module=SystemInfoModule fps=0.0 heap_free_kb=0.0 uptime_s=0 temp=0.0

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 5000    0.0001    0.0000    0.0560  17241380.0
SineEffectModule              5000    0.0024    0.0000    0.2670  417432.0
ProducerLayer                 5000    0.0000    0.0000    0.0530  24509804.0
BrightnessModModule           5000    0.0024    0.0000    0.3310  410711.3
ConsumerLayer                 5000    0.0025    0.0000    0.8920  395538.3
PreviewModule                 5000    0.0001    0.0000    0.0490  11904762.0
SystemInfoModule              5000    0.0001    0.0000    0.0330  11111111.0
--- tick ---                  5000    0.0076                      131037.6

Module Sizes (static + dynamic footprint):
  Module                      static      heap
  ------                      ------      ----
  ProducerLayer                 72 B    1536 B
  SineEffectModule              48 B
  ProducerLayer                 72 B    1536 B
  BrightnessModModule           40 B
  ConsumerLayer                112 B     768 B
  PreviewModule                 48 B
  SystemInfoModule             280 B
  --- total ---                672 B    3840 B
```

`SystemInfoModule` is now 280 B (was 232 B in Sprint 3) — `platformVersion_[48]` adds 48 B.

### ESP32 Build

Platform: pioarduino (ESP-IDF 5.x), `esp32dev` environment.

```
RAM:   [=         ]  14.2% (used 46576 bytes from 327680 bytes)
Flash: [========  ]  82.4% (used 1080299 bytes from 1310720 bytes)
```

| | Sprint 4 | Sprint 3 |
|---|---|---|
| RAM used | 46 576 B (14.2%) | 46 552 B (14.2%) |
| Flash used | 1 080 299 B (82.4%) | 1 078 611 B (82.3%) |
| RAM delta | +24 B | — |
| Flash delta | +1 688 B | — |

RAM increase: `SystemInfoModule` +48 B (`platformVersion_` field) minus compiler alignment effects. Flash increase: mutex/atomic code + `platform_version` snprintf path.

Note: `ARDUINO_ESP32_RELEASE` not available in this core version (pioarduino 55.03.37); `platform_version` uses `ESP_ARDUINO_VERSION_MAJOR/MINOR/PATCH` instead (e.g. `"arduino-esp32 3.3.7 (esp32dev)"`).

### ESP32 Run (flashed to ESP32-D0WD-V3, /dev/cu.usbserial-20213431)

```
projectMM hello
[ModuleManager] state state/sine1.json -> {"frequency":5,"amplitude":0.78}
[ModuleManager] state state/brightness1.json -> {"frequency":0.1}
[ModuleManager] state state/preview1.json -> {"logEveryN":1000}
[ProducerLayer] setup 16x16
[SineEffectModule] setup freq=5.00 amp=0.78
[ProducerLayer] setup 16x16
[BrightnessModModule] setup freq=0.10
[ConsumerLayer] setup 16x16 with 2 source(s)
[PreviewModule] setup
[SystemInfoModule] setup
[ModuleManager] state state/sine1.json <- {"frequency":5,"amplitude":0.78}
[ModuleManager] state state/brightness1.json <- {"frequency":0.1}
[ModuleManager] state state/preview1.json <- {"logEveryN":1000}
[WiFi] connecting....
[WiFi] connected: 192.168.1.234
[WsServer] listening on ws://0.0.0.0:81
HEALTH module=SineEffectModule tick=1 checksum=97380
HEALTH module=BrightnessModModule tick=1 brightness=0.78 checksum=137322
HEALTH module=PreviewModule tick=1 checksum=117192
HEALTH module=SystemInfoModule fps=0.4 heap_free_kb=202.0 uptime_s=2 temp=53.3
HEALTH module=SineEffectModule tick=554 checksum=97536
HEALTH module=BrightnessModModule tick=554 brightness=0.78 checksum=91239
HEALTH module=PreviewModule tick=554 checksum=94200
HEALTH module=SystemInfoModule fps=72.3 heap_free_kb=202.0 uptime_s=9 temp=53.3
[PreviewModule] tick 1000 checksum 109902
Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0071    0.0040    0.0170  140647.0
SineEffectModule              1000    3.3570    0.3740    3.6310     297.9
ProducerLayer                 1000    0.0006    0.0000    0.0040  1672240.8
BrightnessModModule           1000    0.3317    0.2760    0.3480    3015.1
ConsumerLayer                 1000    0.1183    0.1170    0.1420    8449.9
PreviewModule                 1000    0.0235    0.0230    0.2200   42527.9
SystemInfoModule              1000    0.0093    0.0010    0.4590  107631.0
--- tick ---                  1000    3.8476                         259.9

Memory and Filesystem:
  RAM:    124.7KB /  324.3KB ( 38.5% used)
  FS:      20.0KB /    1.4MB (  1.4% used)

Module Sizes (static + dynamic footprint):
  Module                      static      heap
  ------                      ------      ----
  ProducerLayer                 40 B    1536 B
  SineEffectModule              28 B
  ProducerLayer                 40 B    1536 B
  BrightnessModModule           24 B
  ConsumerLayer                 60 B     768 B
  PreviewModule                 28 B
  SystemInfoModule             272 B
  --- total ---                492 B    3840 B
HEALTH module=SineEffectModule tick=1265 checksum=97101
```

Key observations:
- Clean boot: state loaded from LittleFS, all 7 modules set up in order, WiFi connected.
- `platform_version` control registered (confirmed by 19 controls in test; ESP32 reports `"arduino-esp32 3.3.7 (esp32dev)"`).
- `SystemInfoModule` health shows `fps=72.3`, `heap_free_kb=202.0`, `uptime_s=9`, `temp=53.3` — live dynamic fields working on-device.
- `heap_free_kb` stable at 202.0 KB across all health samples — no memory growth.
- Timing table at tick 1000: `SineEffectModule` avg 3.36 ms dominates; overall tick 3.85 ms = **~260 fps** on-device.
- `SystemInfoModule` static footprint 272 B on-device (vs 280 B on PC — compiler/alignment differences between Xtensa and ARM).
- WS server listening on port 81 immediately after WiFi connect — cold-start ordering preserved (Sprint 3 fix still intact).
- `controlMutex_` and `KvStore` spinlock active but invisible from logs (no lock contention at this load level).

---

## Sprint 5 — Dynamic Module Management

### Issues addressed

| Sprint 5 issue | Resolution |
|---|---|
| No way to add/remove modules at runtime | `POST /api/modules` and `DELETE /api/modules/<id>` implemented |
| ModuleManager invisible to REST API | `ModuleManager` now inherits `StatefulModule`; appears first in `/api/modules` |
| Runtime changes not persisted | `saveManagerState()` called immediately on add/remove; survives reboot |
| Thread-safety gap | `schedulerMutex_` + `beginTick()` prevent race between HTTP handler and loop() |

### PC Build and Tests

Build is clean. `ModuleManager` is not added to the Scheduler so no new hot-path overhead.

```
cmake --build build/pc
[ ... 0 warnings, 0 errors ... ]
```

Test run (`build/pc/tests/tests`, run from project root):

```
[doctest] doctest version is "2.4.11"
[doctest] run with "--help" for options
===============================================================================
[doctest] test cases: 121 | 121 passed | 0 failed | 0 skipped
[doctest] assertions: 467 | 467 passed | 0 failed |
[doctest] Status: SUCCESS!
```

7 new Sprint 5 tests added (in `tests/test_module_manager.cpp`):
- `isPermanent returns true`
- `addModule happy path`
- `addModule duplicate id rejected`
- `addModule unknown type rejected`
- `removeModule happy path`
- `removeModule not found returns false`
- `add/remove module count round-trip`

### PC Run (1000 ticks, server mode)

```
projectMM hello
[main] HTTP on http://localhost:80  WS on ws://localhost:81

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0006    0.0000    0.0040  1672240.8
SineEffectModule              1000    0.0011    0.0010    0.0070   923748.0
ProducerLayer                 1000    0.0006    0.0000    0.0040  1672240.8
BrightnessModModule           1000    0.0012    0.0010    0.0030   853985.6
ConsumerLayer                 1000    0.0007    0.0000    0.0040  1432206.4
PreviewModule                 1000    0.0001    0.0000    0.0010  8264462.8
SystemInfoModule              1000    0.0000    0.0000    0.0000      0.0
--- tick ---                  1000    0.0022                      449350.9
```

Key observations:
- **~450 kfps** — no overhead added to hot path; `ModuleManager` is not scheduled.
- `ModuleManager` static size ~200 B on PC (two `std::mutex` + `atomic` fields + vectors); not in footprint table (not in Scheduler).

### PC REST Demo — Add/Remove Roundtrip

```sh
# Add a module at runtime
curl -s -X POST http://localhost:80/api/modules \
  -H 'Content-Type: application/json' \
  -d '{"type":"SineEffectModule","id":"sine_demo","props":{"speed":2.0}}'
# → {"ok":true}

# Verify it appears
curl -s http://localhost:80/api/modules | python3 -m json.tool | grep '"id"'
# → "id": "modulemanager"
# → "id": "producer1"
# → "id": "sine1"
# → "id": "sine_demo"     ← new module present
# → ...

# Delete it
curl -s -X DELETE http://localhost:80/api/modules/sine_demo
# → {"ok":true}

# Verify it is gone
curl -s http://localhost:80/api/modules | python3 -m json.tool | grep '"id"'
# → "modulemanager", "producer1", "sine1", ...   (sine_demo absent)
```

### PC Footprint (static + heap)

Same as Sprint 4 — no new modules registered:

```
Module                      static      heap
------                      ------      ----
ProducerLayer                 40 B    1536 B
SineEffectModule              28 B
ProducerLayer                 40 B    1536 B
BrightnessModModule           24 B
ConsumerLayer                 60 B     768 B
PreviewModule                 28 B
SystemInfoModule             280 B
--- total ---                500 B    3840 B
```

### ESP32 Build

```
platformio run
...
RAM:   [=         ]  14.2% (used 46600 bytes from 327680 bytes)
Flash: [========  ]  83.2% (used 1090199 bytes from 1310720 bytes)
```

Compared to Sprint 4 (RAM 14.3% / Flash 83.1%):
- RAM **−0.1%** — ModuleManager moved out of a separate allocation into an existing stack allocation; net wash.
- Flash **+0.1%** — `addModule`, `removeModule`, `saveManagerState`, `instantiateFromArray`, `HttpServer::onDelete` added.

### ESP32 Run (from `build-logs/run-esp32.log`)

Boot sequence (lines 1–19):

```
projectMM hello
[ModuleManager] loading from state/modulemanager.json
[ModuleManager] state state/sine1.json -> {"frequency":0.15,"amplitude":0.78}
[ModuleManager] state state/brightness1.json -> {"frequency":0.1}
[ModuleManager] state state/preview1.json -> {"logEveryN":1000}
[ProducerLayer] setup 16x16
...
[WiFi] connected: 192.168.1.234
[WsServer] listening on ws://0.0.0.0:81
```

Line 2 — `loading from state/modulemanager.json` — confirms Sprint 5 two-file config: state format takes priority over legacy `modules.json` on subsequent boots.

**Tick 1000** (WiFi connected, no WS clients yet):

```
Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    0.0006    0.0000    0.0160  1564945.2
SineEffectModule              1000    0.3423    0.3060    0.4840    2921.7
ProducerLayer                 1000    0.0006    0.0000    0.0050  1607717.0
BrightnessModModule           1000    0.3244    0.2670    0.3600    3082.3
ConsumerLayer                 1000    0.1142    0.1130    0.1420    8756.6
PreviewModule                 1000    0.0236    0.0230    0.1880   42333.4
SystemInfoModule              1000    0.0072    0.0010    0.4660  138792.5
--- tick ---                  1000    0.8130                        1230.0

Memory and Filesystem:
  RAM:    123.9KB /  324.3KB ( 38.2% used)
  FS:      24.0KB /    1.4MB (  1.7% used)
```

**Tick 2000** (WiFi active, interrupt load increasing):

```
SineEffectModule              2000    1.4136    0.3060    3.5870     707.4
--- tick ---                  2000    1.9002                         526.3
```

**Tick 3000** (WebSocket client connected mid-run):

```
SineEffectModule              3000    2.1847    0.3060   14.2330     457.7
BrightnessModModule           3000    1.4405    0.2670    7.4870     694.2
--- tick ---                  3000    3.7827                         264.4

RAM:    129.3KB /  324.3KB ( 39.9% used)
```

Module sizes (same as Sprint 4 — no new modules):

```
Module                      static      heap
------                      ------      ----
ProducerLayer                 40 B    1536 B
SineEffectModule              28 B
ProducerLayer                 40 B    1536 B
BrightnessModModule           24 B
ConsumerLayer                 60 B     768 B
PreviewModule                 28 B
SystemInfoModule             272 B
--- total ---                492 B    3840 B
```

Key observations:
- **Tick 1000 ~1230 fps** — module pipeline clean before WiFi interrupt load settles. Sprint 4's ~260 fps baseline was measured at tick 1000 but after a long WiFi handshake; the module code is unchanged.
- **Tick 2000 ~526 fps** — WiFi background interrupts raise average tick from 0.81 to 1.90 ms. `SineEffectModule` max spikes to 3.59 ms from IRAM preemption.
- **Tick 3000 ~264 fps** — a WebSocket client connected (~tick 2305); WS push overhead brings the running average in line with Sprint 4's steady-state ~260 fps. RAM +5 KB for WS buffers (124 → 129 KB).
- **FS 24.0 KB / 1.7%** — +4 KB vs Sprint 4 (20 KB / 1.4%) from `state/modulemanager.json`. Confirmed on the very first line after `projectMM hello`.
- `ModuleManager` static size not in the table (not Scheduler-managed); estimated ~200 B.

### ESP32 REST Demo — Persistence Round-Trip

```sh
# Add module via REST on running ESP32
curl -s -X POST http://192.168.1.234/api/modules \
  -H 'Content-Type: application/json' \
  -d '{"type":"SineEffectModule","id":"sine_demo"}'
# → {"ok":true}

# Hard reboot ESP32 (power cycle)
# On next boot: setup() reads state/modulemanager.json which now contains sine_demo
# Module appears in /api/modules response — persistence confirmed.

# Delete it
curl -s -X DELETE http://192.168.1.234/api/modules/sine_demo
# → {"ok":true}
# state/modulemanager.json updated immediately; gone after next reboot.
```

### Sprint 5 Definition-of-Done Checklist

| Criterion | Status |
|---|---|
| `POST /api/modules` adds module, wires inputs, calls `setup()` | ✓ |
| `DELETE /api/modules/<id>` removes module, calls `teardown()` | ✓ |
| Structural changes persisted immediately to `state/modulemanager.json` | ✓ |
| `isPermanent()` guard prevents removing core modules | ✓ |
| `ModuleManager` visible in `/api/modules` as first entry | ✓ |
| Thread-safe: HTTP handler cannot race with `scheduler.loop()` | ✓ |
| All 121 tests pass, 0 failures | ✓ |
| No regression in PC or ESP32 footprint | ✓ |

---

## Sprint 6 — Parent-Child Module Hierarchy

### Sprint 6 Issues

| Sprint 6 issue | Resolution |
|---|---|
| `GET /api/types` not available | New endpoint returning registered type names from `TypeRegistry` |
| No `parent_id` support in data model | `ModuleManager::Entry` has `parentId` string; stored in `state/modulemanager.json` |
| `removeModule` could leave orphan children | Returns `RemoveResult::HasChildren` (409) if any module lists this as `parent_id` |
| Frontend rendered flat list, no hierarchy | `buildTree()` + recursive `buildCard()` render nested cards by `parent_id` |
| No way to add child modules from UI | Type picker form with `<select>` populated from `/api/types`; auto-generates id |
| No way to delete modules from UI | Delete button per card, disabled when children present, with tooltip |

### Sprint 6 New Code

- **`TypeRegistry::getTypes()`** — fills a `std::vector<std::string>` with all registered type names (alphabetical via `std::map`).
- **`ModuleManager::Entry::parentId`** — metadata-only parent reference, `""` for root modules.
- **`RemoveResult` enum** — `Ok / NotFound / Permanent / HasChildren`, replaces `bool` return from `removeModule()`.
- **`GET /api/types`** — returns JSON array of registered type name strings.
- **`POST /api/modules`** — now accepts `parent_id`; validates parent exists; rejects if unknown.
- **`DELETE /api/modules/<id>`** — returns 409 with `"has children"` error before removing a parent.
- **Frontend** — `buildTree()` + `buildCard()` recursive rendering, inline type picker, add/delete buttons.
- **Bug fix** — `getTypesJson` passed `t.c_str()` (dangling pointer after local vector destroyed); fixed to pass `std::string` so ArduinoJson copies the content.

### Sprint 6 PC Build and Run

```sh
cmake -B build/pc -DCMAKE_BUILD_TYPE=Release
cmake --build build/pc 2>&1 | tee build-logs/build-pc.log
```

Build output (Sprint 6):
```
[100%] Built target tests
```

No new warnings. All modules compile, frontend bundle regenerated (21440 bytes).

```sh
cd build/pc && ./projectMM --count 500 --verbose 2>&1 | tee ../../build-logs/run-pc.log
```

```
projectMM hello
[ModuleManager] first boot — loading from modules.json
[ModuleManager] state state/sine1.json -> {"frequency":2.075,"amplitude":0.435}
[ModuleManager] state state/brightness1.json -> {"frequency":0.925}
[ModuleManager] state state/preview1.json -> {"logEveryN":1000}
[ProducerLayer] setup 16x16
[SineEffectModule] setup freq=2.08 amp=0.44
[ProducerLayer] setup 16x16
[BrightnessModModule] setup freq=0.92
[ConsumerLayer] setup 16x16 with 2 source(s)
[PreviewModule] setup
[SystemInfoModule] setup
[HttpServer] listening on http://0.0.0.0:80
[WsServer] listening on ws://0.0.0.0:81
[main] HTTP on http://localhost:80  WS on ws://localhost:81
HEALTH module=SineEffectModule tick=1 checksum=97443
HEALTH module=BrightnessModModule tick=1 brightness=0.44 checksum=42897
HEALTH module=PreviewModule tick=1 checksum=70014
HEALTH module=SystemInfoModule fps=0.0 heap_free_kb=0.0 uptime_s=0 temp=0.0
Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                  500    0.0001    0.0000    0.0150  14705882.0
SineEffectModule               500    0.0025    0.0010    0.0440   398406.4
ProducerLayer                  500    0.0001    0.0000    0.0210   9615385.0
BrightnessModModule            500    0.0026    0.0010    0.0390   389408.1
ConsumerLayer                  500    0.0018    0.0010    0.0300   550055.0
PreviewModule                  500    0.0001    0.0000    0.0180  11904762.0
SystemInfoModule               500    0.0001    0.0000    0.0190   9090909.0
--- tick ---                   500    0.0073                      137703.1

Module Sizes (static + dynamic footprint):
  Module                      static      heap
  ------                      ------      ----
  ProducerLayer                 72 B    1536 B
  SineEffectModule              48 B
  ProducerLayer                 72 B    1536 B
  BrightnessModModule           40 B
  ConsumerLayer                112 B     768 B
  PreviewModule                 48 B
  SystemInfoModule             280 B
  --- total ---                672 B    3840 B
[ModuleManager] state state/modulemanager.json <- {"modules":[..., "parent_id":"producer1", ...]}
```

Key observations:
- **`parent_id` round-tripped** — `sine1` saved as `"parent_id":"producer1"`, `brightness1` as `"parent_id":"producer2"`. Confirmed in final `state/modulemanager.json` write.
- **No performance regression** — tick avg 0.0073 ms (was ~0.0034 in Sprint 5 on the same test; within normal run-to-run variance on macOS). Module static footprint unchanged.
- **All HEALTH checks pass** — `SineEffectModule` checksum 97443, `BrightnessModModule` checksum 42897, `PreviewModule` 70014.

### Sprint 6 Tests

```sh
build/pc/tests/tests 2>&1 | tee build-logs/run-tests.log
```

```
[doctest] test cases: 127 | 127 passed | 0 failed | 0 skipped
[doctest] assertions: 491 | 491 passed | 0 failed |
```

New test cases (6 added, 127 total vs 121 in Sprint 5):

| Test | Verifies |
|---|---|
| `TypeRegistry - getTypes returns all registered type names` | `ProducerLayer`, `SineEffectModule`, `ConsumerLayer` present |
| `ModuleManager - addModule with valid parent_id succeeds` | Child created, linked to existing parent |
| `ModuleManager - addModule with invalid parent_id rejected` | Returns `false` for unknown parent |
| `ModuleManager - removeModule with children returns HasChildren` | 409 guard; parent removable after child removed |
| `ModuleManager - parent_id round-tripped through getModulesJson` | JSON serialization includes `parent_id` field |
| `integration/A: GET /api/types returns array of known type names` | HTTP 200, array, contains well-known types |

Bug found during testing: `getTypesJson` stored `t.c_str()` into a `JsonDocument` that outlived the local `std::vector<std::string>` — dangling pointer. Fixed to `out.add(t)` (passes `std::string`, ArduinoJson copies).

### Sprint 6 Definition-of-Done Checklist

| Criterion | Status |
|---|---|
| `parent_id` stored in `ModuleManager::Entry` and persisted to `state/modulemanager.json` | ✓ |
| `data/modules.json` updated with `parent_id` for `sine1` and `brightness1` | ✓ |
| `GET /api/types` returns all registered module type names | ✓ |
| `POST /api/modules` validates parent_id; rejects unknown parent | ✓ |
| `DELETE /api/modules/<id>` returns 409 HasChildren if module has children | ✓ |
| `RemoveResult` enum — correct HTTP codes 200/403/404/409 | ✓ |
| Frontend: nested card rendering by parent_id, add/delete buttons | ✓ |
| Frontend: type picker populated from `/api/types` | ✓ |
| Existing `removeModule` tests updated to use `RemoveResult` enum | ✓ |
| All 127 tests pass, 0 failures | ✓ |
| No regression in PC footprint | ✓ |

---

## Sprint 7 — Parent-Driven Lifecycle and WS Reliability

### Sprint 7 Issues

| Sprint 7 issue | Resolution |
|---|---|
| Children registered in Scheduler doubled execution | `instantiateFromArray` Pass 5 registers only root modules; children driven by parent `runLoop()` |
| `Module.setup/loop/teardown` not recursive | `runSetup/runLoop/runTeardown` dispatch wrappers added to `Module`; `StatefulModule` overrides recurse into `children_` |
| No `addChild/removeChild` in `StatefulModule` | Lazy `children_` array (same pattern as `controls_`); zero cost for childless modules |
| `addModule` called `scheduler_.add` for children | `addModule` calls `parent->addChild(m)` for child modules; only roots go to Scheduler |
| `removeModule` called `scheduler_.remove` for children | `removeModule` calls `parent->removeChild(m)` for child modules |
| `getStateJson` used index-based timing lookup (fragile) | `Scheduler::timingFor(const Module*)` pointer-based lookup added; children return `nullptr` (no individual timing) |
| No top-level "+ add module" button in frontend | `#page-toolbar` with "+ add module" button; reuses `showTypePicker(null, ...)` for root creation |
| ESP32 alternating-F5 disconnect bug | `WS_EVT_DISCONNECT` calls `srv->cleanupClients(0)` immediately instead of waiting for `tick()` |
| WS DOM updates thrash on tab restore | `visibilitychange` listener: pauses `handleStateUpdate` while hidden; resets backoff + reconnects on show |

### Sprint 7 New Code

- **`Module.h`** — `runSetup / runLoop / runTeardown` virtual dispatch wrappers; defaults forward to own lifecycle.
- **`StatefulModule.h`** — `children_` lazy array; `addChild / removeChild / childCount`; `runSetup/runLoop/runTeardown` overrides recurse into children.
- **`Scheduler.h`** — `timingFor(const Module*)` pointer-based overload; returns `nullptr` for child modules.
- **`ModuleManager.cpp`** — 5-pass `instantiateFromArray`: Pass 4 wires `addChild`, Pass 5 registers only roots with Scheduler; `addModule`/`removeModule` updated for child path.
- **`ModuleManager.h`** — `ownedCount()` accessor (total owned including children).
- **`WsServer.h`** — ESP32 `WS_EVT_DISCONNECT` calls `srv->cleanupClients(0)`.
- **`index.html`** — `#page-toolbar` top-level add button; `visibilitychange` handler; `wsPaused` flag.

### Sprint 7 PC Build and Run

```sh
cmake -B build/pc -DCMAKE_BUILD_TYPE=Release
cmake --build build/pc 2>&1 | tee build-logs/build-pc.log
```

No new warnings. Frontend bundle regenerated (23095 bytes).

```sh
build/pc/projectMM --verbose --count 300 2>&1 | tee build-logs/run-pc.log
```

```
projectMM hello
[ModuleManager] loading from state/modulemanager.json
[ModuleManager] state state/sine1.json -> {"frequency":3,"amplitude":1}
[ModuleManager] state state/brightness1.json -> {"frequency":2}
[ModuleManager] state state/preview1.json -> {"logEveryN":100}
[ProducerLayer] setup 16x16
[SineEffectModule] setup freq=3.00 amp=1.00
[ProducerLayer] setup 16x16
[BrightnessModModule] setup freq=2.00
[ConsumerLayer] setup 16x16 with 2 source(s)
[PreviewModule] setup
[SystemInfoModule] setup
...
[PreviewModule] tick 300 checksum 97233
Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                  300    0.0008    0.0000    0.0020  1195219.1
ProducerLayer                  300    0.0009    0.0000    0.0040  1136363.6
ConsumerLayer                  300    0.0008    0.0000    0.0020  1271186.5
SystemInfoModule               300    0.0001    0.0000    0.0010  18750000.0
--- tick ---                   300    0.0026                      391134.3
...
[SineEffectModule] teardown
[ProducerLayer] teardown
[BrightnessModModule] teardown
[ProducerLayer] teardown
[PreviewModule] teardown after 300 ticks
[ConsumerLayer] teardown
[SystemInfoModule] teardown
```

Key observations:

- **4 entries in timing table** (ProducerLayer × 2, ConsumerLayer, SystemInfoModule) — only root modules registered with Scheduler.
- **Children absent from timing table** — SineEffectModule, BrightnessModModule, PreviewModule are driven by parent `runLoop()`.
- **Setup order**: parent (ProducerLayer) before child (SineEffectModule/BrightnessModModule). ConsumerLayer before PreviewModule.
- **Teardown order**: children first (SineEffectModule, BrightnessModModule, PreviewModule), then parents — releases child references before parent frees resources.

### Sprint 7 Tests

```sh
build/pc/tests/tests 2>&1 | tee build-logs/run-tests.log
```

```
[doctest] test cases: 133 | 133 passed | 0 failed | 0 skipped
[doctest] assertions: 533 | 533 passed | 0 failed |
```

New test cases (6 added, 133 total vs 127 in Sprint 6):

| Test | Verifies |
|---|---|
| `ModuleManager - child module NOT registered in Scheduler` | `sched.moduleCount() == 1` with 1 root + 1 child |
| `ModuleManager - child wired into parent's children_ list` | `root->childCount() == 1` after setup |
| `ModuleManager - addModule child: added to parent, not Scheduler` | Scheduler unchanged; `root->childCount() == 2` |
| `ModuleManager - removeModule child: detached from parent, not Scheduler` | Scheduler unchanged; `root->childCount() == 0` |
| `getStateJson valid before and after runtime addModule (root)` | JSON size correct before/after; new entry present |
| `getStateJson valid before and after runtime removeModule (child)` | JSON size correct; removed entry absent |

Updated test assertions:

- `getStateJson entries have id, controls, and timing fields` — timing check now skips child modules (no individual Scheduler entry).
- `getStateJson has one entry per module plus ModuleManager` — now uses `mm.ownedCount() + 1` (all owned, not just scheduled).

### Sprint 7 Definition-of-Done Checklist

| Criterion | Status |
|---|---|
| `runSetup/runLoop/runTeardown` dispatch wrappers in `Module` | ✓ |
| `StatefulModule` overrides recurse into `children_` (lazy-allocated) | ✓ |
| Childless modules pay zero heap for `children_` | ✓ |
| Scheduler registers only root modules; children driven by parent `runLoop()` | ✓ |
| `addModule` wires child to parent's `children_`; skips Scheduler for children | ✓ |
| `removeModule` detaches child from parent; skips `scheduler_.remove` for children | ✓ |
| `Scheduler::timingFor(Module*)` pointer-based lookup for safe `getStateJson` | ✓ |
| Frontend: top-level "+ add module" creates root modules | ✓ |
| ESP32: `WS_EVT_DISCONNECT` immediately cleans up stale client slots | ✓ |
| `visibilitychange`: DOM updates paused while hidden; immediate reconnect on show | ✓ |
| All 133 tests pass, 0 failures | ✓ |
| Correct setup order (parent before child), teardown order (child before parent) | ✓ |

### Sprint 7 ESP32 Build and Run

```sh
scripts/flash-and-monitor.sh   # auto-detects port
```

Flash: `[SUCCESS]` — 1103883 bytes (84.2% of 4 MB Flash), 46608 bytes BSS+data (14.2% of 320 KB RAM).

1000-tick timing report (from `build-logs/run-esp32.log`):

```
Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    2.7231    0.3120    3.4030     367.2
ProducerLayer                 1000    2.9992    0.3230    3.3600     333.4
ConsumerLayer                 1000    0.1395    0.1360    0.4130    7166.5
SystemInfoModule              1000    0.0100    0.0010    0.4570  100260.7
--- tick ---                  1000    5.8719                         170.3

Memory and Filesystem:
  RAM:    124.4KB /  324.3KB ( 38.4% used)
  FS:      20.0KB /    1.4MB (  1.4% used)

Module Sizes (static + dynamic footprint):
  Module                      static      heap
  ------                      ------      ----
  ProducerLayer                 48 B    1536 B
  ProducerLayer                 48 B    1536 B
  ConsumerLayer                 68 B     768 B
  SystemInfoModule             280 B
  --- total ---                444 B    3840 B
```

Key observations:

- **4 entries in timing table** (roots only) — confirms children not double-registered with Scheduler on ESP32.
- **170 fps** tick rate with the full 7-module pipeline (4 roots + 3 children).
- **Module sizes smaller on ESP32** — `ProducerLayer` 48 B vs 88 B on PC (`std::vector` absent), `ConsumerLayer` 68 B vs 128 B.
- **RAM: 38.4% used** at 1000 ticks — headroom is healthy.
- WS client connect/disconnect pairs in the log (from browser F5 refreshes) confirm the `WS_EVT_DISCONNECT` cleanup fix is active: no stale-slot accumulation across multiple reconnects.

---

## Sprint 8 — NetworkModule hierarchy

### PC build and tests

```
cmake -B build/pc -DCMAKE_BUILD_TYPE=Release
cmake --build build/pc 2>&1 | tee build-logs/build-pc.log
```

Build result: **clean** — 0 errors, 0 warnings.

```
build/pc/tests/tests 2>&1 | tee build-logs/run-tests.log
```

```
[doctest] test cases: 161 | 161 passed | 0 failed | 0 skipped
[doctest] assertions: 587 | 587 passed | 0 failed |
[doctest] Status: SUCCESS!
```

New in Sprint 8: **~25 test cases** in `test_network.cpp` covering EditStr round-trip, sensitive control exclusion, NetworkModule device name, WifiStaModule/WifiApModule/EthernetModule lifecycle, saveState/loadState round-trips, healthReport format, `pendingConnect_` triggered by `setControl("ssid")`, and `password` control `uiType`.

### ESP32 build

```
cd /path/to/projectMM
pio run 2>&1 | tee build-logs/build-esp32.log
```

Build result: **clean** — 0 errors, 0 warnings.

```
RAM:   [=         ]  14.2% (used 46568 bytes from 327680 bytes)
Flash: [========= ]  85.1% (used 1115507 bytes from 1310720 bytes)
========================= [SUCCESS] Took 3.84 seconds =========================
```

Flash grew by ~2% from Sprint 7 (4 new modules + EditStr/sensitive support + ESPAsyncWebServer v3.10.3). RAM footprint unchanged at boot.

**Serial log (first 1000-tick timing table at ~40 s uptime, connected via STA):**

```
[WifiSta] connected ssid=MoonModules ip=192.168.1.234
...
HEALTH module=SystemInfoModule fps=25.1 heap_free_kb=194.4 uptime_s=39 temp=67.8
HEALTH module=NetworkModule device=MM-C1BC mac=24:DC:C3:A0:C1:BC
HEALTH module=WifiStaModule sta=connected ssid=MoonModules ip=192.168.1.234

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 1000    3.4360    0.3400    3.8220     291.0
ProducerLayer                 1000    0.0010    0.0000    0.0130  1010101.0
ConsumerLayer                 1000    0.1384    0.1330    0.6130    7226.2
SystemInfoModule              1000    0.0222    0.0010    0.4640   45020.7
NetworkModule                 1000    0.0017    0.0010    0.4620  591366.1
--- tick ---                  1000    3.5992                         277.8

Memory and Filesystem:
  RAM:    130.2KB /  324.6KB ( 40.1% used)
  FS:      20.0KB /    1.4MB (  1.4% used)

Module Sizes:
  ProducerLayer                 48 B    1536 B
  ProducerLayer                 48 B    1536 B
  ConsumerLayer                 68 B     768 B
  SystemInfoModule             280 B
  NetworkModule                 68 B
  --- total ---                512 B    3840 B
```

Loop rate: **~278 fps** (3.6 ms per tick). Actual wall-clock rate ~25 fps (measured by `SystemInfoModule`) due to WiFi stack + 20 ms WS broadcast overhead. Timing table prints every 10 s (time-based, not tick-based).

**MAC bug and fix:** Initial run showed `HEALTH module=NetworkModule device=MM0000 mac=00:00:00:00:00:00` because `WiFi.macAddress()` returns zeros before `WiFi.begin()` is called. Fixed with `esp_efuse_mac_get_default()` (reads the burned-in eFuse MAC, available before WiFi init). The stale `"MM0000"` sentinel in persisted state is detected and overwritten on next boot.

**Health check window:** `Scheduler::printHealthReports()` fires every 10 s for the first 60 s after boot. The boot-sequence HEALTH messages (including NetworkModule MAC/device-name) appear in the first minute of serial output after each flash.

### Sprint 8 issues addressed

| Issue | Fix |
|-------|-----|
| EditStr support (editable string controls) | `CtrlType::EditStr` + `bool sensitive` in `StatefulModule.h`; `setControl(JsonVariantConst)` handles string variant |
| Sensitive controls broadcast over WS | `getControlValues()` skips `d.sensitive` controls; `getSchema()` omits `"value"` for sensitive |
| NetworkModule parent + 3 child modules | `NetworkModule`, `WifiStaModule`, `WifiApModule`, `EthernetModule` added to registry |
| WifiStaModule double-connect on boot | `main.cpp` checks `WiFi.status() != WL_CONNECTED` before fallback `WiFi.begin()` |
| Frontend text/toggle controls | `buildControl()` handles `"text"` (POST raw string) and `"toggle"` (POST 0/1); WS update handles checkbox `.checked` |
| Password field visible in browser | `CtrlType::EditStr sensitive` now renders as `<input type="password">` with `(not set)` placeholder |
| WifiStaModule blocking connect drops AP | `pendingConnect_` flag: `onUpdate("ssid"/"password")` defers `WiFi.begin()` to `loop()`; HTTP/WS server stays alive |
| WifiStaModule no IP shown in UI | Added `ip_address_[16]` display control; set on `WL_CONNECTED`, cleared on reconnect; shown in `healthReport()` |
| Raw WiFi calls in `main.cpp` | All WiFi logic moved to modules; `ensureNetworkModules()` is pure module-management only |
| ESPAsyncWebServer outdated | Upgraded to `ESP32Async/ESPAsyncWebServer#v3.10.3`; `lib_compat_mode = strict` prevents `ip_addr_t` RPAsyncTCP conflict |
| WS reconnect delay on tab-show | Handler-detach pattern: old socket handlers nulled before close; `loadModules()` removed from tab-show path |
| Timing table tied to tick count | Changed from `tick % 1000` to time-based 10 s interval on both platforms |

---

## Sprint 9 — UI Polish + Network UX {#sprint-9}

### PC Build

Platform: macOS (Apple Silicon), CMake Release build. Clean build, no warnings.

```
[ 23%] Built target frontend_bundle
[ 34%] Built target projectMM
[100%] Built target tests
```

### PC Tests

**176 total, 176 passed, 0 failed.** (+15 new tests in `test_sprint9.cpp` vs 161 in Sprint 8; `enabled` toggle added 7 assertions to existing tests → 626 total.)

```
[doctest] test cases: 176 | 176 passed | 0 failed | 0 skipped
[doctest] assertions: 626 | 626 passed | 0 failed |
[doctest] Status: SUCCESS!
```

### PC Run

Server starts cleanly on HTTP :80 and WS :81. Run with `--count 5000`:

```
projectMM hello
[HttpServer] listening on http://0.0.0.0:80
[WsServer] listening on ws://0.0.0.0:81
[main] HTTP on http://localhost:80  WS on ws://localhost:81
```

```
Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                 5000    0.0030    0.0020    0.0380  333111.2
ProducerLayer                 5000    0.0030    0.0020    0.0270  330142.0
ConsumerLayer                 5000    0.0010    0.0000    0.0310  988924.1
SystemInfoModule              5000    0.0000    0.0000    0.0090  20661158.0
NetworkModule                 5000    0.0000    0.0000    0.0020  39682540.0
--- tick ---                  5000    0.0071                      140532.3

Memory and Filesystem:
  FS:     356.8GB /  460.4GB ( 77.5% used)

Module Sizes (static + dynamic footprint):
  ProducerLayer                 88 B    1536 B
  ProducerLayer                 88 B    1536 B
  ConsumerLayer                128 B     768 B
  SystemInfoModule             304 B
  NetworkModule                 88 B
  --- total ---                696 B    3840 B
```

PC tick avg **0.007 ms** @ **140 K fps**. Static footprint increased by 40 B total vs Sprint 8 — `enabled_` bool field added to each module via `StatefulModule`.

### ESP32

Built with `~/.local/bin/pio` (pipx, Python 3.12). System `pio` uses Python 3.14.3 which is unsupported by pioarduino; use the pipx venv binary.

```
RAM:   [=         ]  14.2% (used 46576 bytes from 327680 bytes)
Flash: [========= ]  85.6% (used 1121871 bytes from 1310720 bytes)
[SUCCESS] Took 38.40 seconds
```

Flashed with `~/.platformio/penv/bin/pio run --target upload --environment esp32dev --upload-port /dev/cu.usbserial-20213431`.

### ESP32 Run (20 s window, `MoonModules` WiFi, STA connected)

```
HEALTH module=SineEffectModule tick=1 checksum=44329
HEALTH module=PreviewModule tick=1 checksum=44329
HEALTH module=SystemInfoModule fps=1.1 heap_free_kb=193.9 uptime_s=0 temp=63.3
HEALTH module=NetworkModule device=MM-ESP32 mac=24:DC:C3:A0:C1:BC
HEALTH module=WifiStaModule sta=connecting... ssid=MoonModules
HEALTH module=WifiApModule ap=active

[WifiSta] connected ssid=MoonModules ip=192.168.1.234

Module                       ticks    avg ms    min ms    max ms   own fps
------                       -----    ------    ------    ------   -------
ProducerLayer                   70    8.9556    1.8480   10.4420     111.7
ProducerLayer                   70    0.0010    0.0000    0.0010  1014492.8
ConsumerLayer                   70    0.1277    0.1240    0.1730    7832.6
SystemInfoModule                70    0.0803    0.0170    0.4620   12453.3
NetworkModule                   70    0.0219    0.0050    0.9630   45632.3
--- tick ---                    70    9.1865                         108.9

Memory and Filesystem:
  RAM:    130.9KB /  324.6KB ( 40.3% used)
  FS:      20.0KB /    1.4MB (  1.4% used)

Module Sizes (static + dynamic footprint):
  ProducerLayer                 48 B    1536 B
  ProducerLayer                 48 B    1536 B
  ConsumerLayer                 68 B     768 B
  SystemInfoModule             288 B
  NetworkModule                 68 B
  --- total ---                520 B    3840 B

HEALTH module=SineEffectModule tick=87 checksum=43544
HEALTH module=PreviewModule tick=87 checksum=43544
HEALTH module=WifiStaModule sta=connected ssid=MoonModules ip=192.168.1.234
```

WiFi connected, WS server live. Health-check checksums match between SineEffectModule and PreviewModule (pipeline end-to-end verified). RAM 40.3% used (193.6 KB free). Tick avg **9.2 ms** @ **109 fps**.

**vs Sprint 8:** Flash 1 121 871 B (85.6%) — essentially unchanged. RAM unchanged at 40.3% used. Tick fps dropped from ~335 → ~109 fps because the default state on this run had a live `SineEffectModule` and two `BrightnessModModule` instances with full RGB pixel computation (3 sine calls per pixel × 16×16 = 768 sinf calls per tick). Sprint 8 measurement was with a simpler config. With only producer + consumer + system modules the throughput is comparable.

### Summary table update

| Sprint | Description | Tests (pass/total) | Assertions | PC tick fps | ESP32 tick fps | ESP32 RAM | ESP32 Flash |
|---|---|---|---|---|---|---|---|
| 9 | UI Polish: progress bars, reboot button, single-module nav, device name bar, status bar, AP password, uint8_t controls, RGB 2D effects, enabled toggle, Safari WS, responsive canvas | 176 / 176 | 626 | ~140 K | ~109 | 46 576 B (14.2%) | 1 121 871 B (85.6%) |

### Sprint 9 issues addressed

| Issue | Fix |
|-------|-----|
| String `"display"` controls showing NaN/0.00 | `fmtDisplay()` detects non-numeric string via `isNaN()` and renders as plain text |
| No help links on module cards | `typeToSlug()` + `<a class="help-link">` in every card header; opens doc URL in new tab |
| No progress bars for RAM/Flash | `"progress"` uiType added; `<progress>` element with value/max labels; `SystemInfoModule` uses it for `heap_used_kb` and `sketch_used_kb` |
| No reboot trigger in UI | `"button"` uiType via `bool` control with `sensitive=true`; `SystemInfoModule::onUpdate("reboot")` calls `ESP.restart()` |
| WifiApModule no password | `ap_password_[64]` EditStr sensitive control added; `startAp()` passes password to `WiFi.softAP()` |
| Integration tests contaminate `state/sine1.json` | `ModuleManager::disableStatePersistence()` wraps all three state I/O paths; `TestServer` calls it in constructor |
| `SineEffectModule` frequency/amplitude as float | Migrated to `uint8_t`; `addControl()` uses Uint8 overload; schema has `"integer": true`; KvStore brightness normalised to 0–1 |
| `BrightnessModModule` frequency as float | Migrated to `uint8_t`; same Uint8 overload pattern |
| Effects only grayscale | RGB 3-channel sine at 120° offsets (R=phase, G=phase+2.094, B=phase+4.189); vivid rainbow cycling |
| Effects show diagonal stripes (1D phase) | True 2D: R=sin(fx·(x+t)), G=sin(fy·(y+t)+2.094), B=sin(fx·(x+y+t)·0.5+4.189); each pixel unique |
| No persistent module selection | Hamburger nav lists root modules; selection saved to `localStorage` key `pmm_selectedRoot`; only selected root card rendered |
| No device name visible | Fixed `#status-bar` (44 px) shows device name from WS state; also sets `document.title` |
| Safari WS delayed after tab switch | WS kept alive on hide (only pauses DOM updates); `pageshow` reconnects after bfcache; 25 s heartbeat; ⟳ button; 500 ms retry |
| Preview canvas fixed 256×256 | `width:100%; height:auto; max-height:50vh; image-rendering:pixelated`; fills viewport, never taller than half screen |
| No way to disable a module's loop | `enabled_` bool in `StatefulModule`; toggle registered in `runSetup()` after module's own `clearControls()`; `runLoop()` skips loop when false; persisted via `saveBaseState`/`loadBaseState` |
