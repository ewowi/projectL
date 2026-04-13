# HelloModule

> A minimal Module that counts ticks and logs periodically. Used to verify the Module lifecycle, the Scheduler, and the hot-path timing harness. Not a production Module.

---

## What it does

`HelloModule` increments a counter on every `loop()` call and prints a log line every N ticks (default 100). On `teardown()` it resets the counter to zero, demonstrating the zero-residue invariant all Modules must satisfy.

---

## Controls

| Parameter | Type | Default | Description |
|---|---|---|---|
| `logEveryN` | constructor arg | 100 | Print a log line every this many ticks |

JSON schema controls are added in phase 4. HelloModule has no hot-path output and no runtime-configurable controls for now.

---

## Platform notes

Runs on PC and ESP32 without modification. Uses `printf`, which on ESP32 Arduino outputs to the USB serial port after `Serial.begin()`.

---

## Footprint (`esp32dev`, phase 2 baseline)

| | Used | Available |
|---|---|---|
| RAM | 13 764 bytes (4.2%) | 327 680 bytes |
| Flash | 144 241 bytes (11.0%) | 1 310 720 bytes |

Delta vs phase 1: +40 bytes RAM, +1 672 bytes Flash (Scheduler + HelloModule).

---

## Build and run results (phase 2)

### PC

Build and tests pass on macOS. See [build-logs/build-pc.log](../../build-logs/build-pc.log) and [build-logs/run-tests.log](../../build-logs/run-tests.log).

```
[doctest] test cases:  4 |  4 passed | 0 failed | 0 skipped
[doctest] assertions: 14 | 14 passed | 0 failed |
[doctest] Status: SUCCESS!
```

PC runtime output ([build-logs/run-pc.log](../../build-logs/run-pc.log)):

```
projectMM hello
[HelloModule] setup
[HelloModule] tick 100
...
Module                       ticks    avg ms    min ms    max ms          fps
HelloModule                   1000    0.0000    0.0000    0.0010  45454544.0
[HelloModule] teardown after 1000 ticks
```

HelloModule runs at ~45 million fps on PC (sub-microsecond loop, timing resolution limit reached).

### ESP32

Build output ([build-logs/build-esp32.log](../../build-logs/build-esp32.log)):

```
RAM:   [          ]   4.2% (used 13764 bytes from 327680 bytes)
Flash: [=         ]  11.0% (used 144241 bytes from 1310720 bytes)
```

Serial output after flashing ([build-logs/run-esp32.log](../../build-logs/run-esp32.log)):

```
Module                       ticks    avg ms    min ms    max ms       fps
------                       -----    ------    ------    ------       ---
HelloModule                  15000    0.0189    0.0000    1.9440   52951.9
[HelloModule] tick 15100
...
```

HelloModule runs at ~52 000 fps on the ESP32 (0.019 ms per loop). The timing table is printed every 1000 ticks.

> **Note — UART saturation inflates measured loop time.** At 52 K fps with `logEveryN=100`, HelloModule was printing ~520 lines/second. A 115200 baud UART can only drain ~460 lines/second, so the TX buffer filled up and `printf` blocked — and that blocking time was measured as part of `loop()`. In phase 3, the tick rate drops to ~314 fps (dominated by SineEffectModule), so only ~3 lines/second are printed and `printf` returns instantly. HelloModule's true code cost is ~1–2 µs; the 19 µs phase 2 average was serial back-pressure, not slow logic. See also [Standards and Guidelines — hot path discipline](../standards-and-guidelines.md#cc).

---

## Source

- [src/modules/HelloModule.h](../../src/modules/HelloModule.h)
- [src/core/Module.h](../../src/core/Module.h)
- [src/core/Scheduler.h](../../src/core/Scheduler.h)
- [tests/test_phase2.cpp](../../tests/test_phase2.cpp)
