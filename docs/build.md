# projectMM — Build

> How to build and run projectMM from source. Architecture is in [architecture.md](architecture.md); the phased implementation plan is in [iterations.md](iterations.md#iteration-5--phased-plan).

---

## First-time setup

Git hooks are installed automatically:

- **PC:** `cmake -B build` (the configure step) installs the hooks.
- **ESP32:** `platformio run` installs the hooks via `scripts/install_hooks.py`.

The pre-commit hook stages any existing build and run logs before each commit, so logs travel with the code automatically. The build itself is never run by the hook — run it manually first, then commit.

If you need to install the hooks without building (e.g. documentation-only work):

```sh
git config core.hooksPath .githooks
```

---

## Requirements

### PC (macOS / Linux / Windows)

- CMake ≥ 3.16
- A C++17-capable compiler (Clang, GCC, or MSVC)
- Git (used by CMake to download [doctest](https://github.com/doctest/doctest) at configure time)

### ESP32 (`esp32dev`)

- [PlatformIO Core CLI](https://docs.platformio.org/en/latest/core/installation/) or PlatformIO IDE
- USB cable to flash

---

## PC Build

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build 2>&1 | tee build-logs/build-pc.log
```

### Run and capture output

```sh
build/projectMM 2>&1 | tee build-logs/run-pc.log
```

Expected output:

```
projectMM hello
[HelloModule] setup
[HelloModule] tick 100
...
Module                       ticks    avg ms    min ms    max ms       fps
HelloModule                   1000    0.0000    0.0000    0.0010  ...
[HelloModule] teardown after 1000 ticks
```

### Run tests and capture output

```sh
build/tests/tests 2>&1 | tee build-logs/run-tests.log
```

Expected output:

```
[doctest] test cases:  4 |  4 passed | 0 failed | 0 skipped
[doctest] assertions: 14 | 14 passed | 0 failed |
[doctest] Status: SUCCESS!
```

---

## ESP32 Build

```sh
platformio run 2>&1 | tee build-logs/build-esp32.log
grep -E "^(RAM|Flash):" build-logs/build-esp32.log
```

These numbers grow as Modules are added. The CI step summary shows them on every run for easy tracking.

### Flash and run on a device

Connect your ESP32 via USB, then:

```sh
scripts/flash-and-monitor.sh                               # auto-detect port, capture 200 lines
scripts/flash-and-monitor.sh /dev/cu.usbserial-20210       # specify port, capture 200 lines
scripts/flash-and-monitor.sh /dev/cu.usbserial-20210 300   # specify port and line count
```

This flashes the firmware and saves the serial output to `build-logs/run-esp32.log`, which the pre-commit hook will stage automatically on your next commit.

To flash and monitor interactively (no log capture):

```sh
platformio run --target upload
platformio device monitor
```

---

## Log files

All logs live in `build-logs/` and are committed alongside the code so the history of build output and run output is visible in git.

| File | Contents | Captured by |
|---|---|---|
| `build-pc.log` | CMake build output | `cmake --build ... \| tee` |
| `build-esp32.log` | PlatformIO build + RAM/Flash footprint | `platformio run \| tee` |
| `run-pc.log` | PC runtime output (timing table) | `build/projectMM \| tee` |
| `run-tests.log` | doctest results (all test cases + assertions) | `build/tests/tests \| tee` |
| `run-esp32.log` | ESP32 serial output | `scripts/flash-and-monitor.sh` |

The pre-commit hook stages whichever of these exist before each commit.

---

## Project layout

```
src/
  main.cpp          Entry point (PC and ESP32, #ifdef ARDUINO)
  core/             Module base class, Scheduler, Timing harness
  modules/          Module implementations
  frontend/         Static HTML/CSS/JS frontend (phase 4+)
tests/
  test_phase1.cpp   Phase 1 doctest sanity check
  test_phase2.cpp   Module lifecycle and Scheduler tests
docs/
  modules/          Per-module documentation pages
build-logs/         Build and run logs (committed)
scripts/            Helper scripts (hook install, flash-and-monitor)
```

---

## CI

GitHub Actions runs on every push to `main` and every pull request:

| Job | Runner | What it does |
|---|---|---|
| PC (macOS) | `macos-latest` | CMake build → run binary → run tests; all logs in step summary and uploaded as artifact |
| ESP32 (`esp32dev`) | `ubuntu-latest` | PlatformIO compile; build log in step summary and as artifact |

ESP32 hardware flashing is not in CI (no device available). Run `scripts/flash-and-monitor.sh` locally to test on real hardware.

See [`.github/workflows/ci.yml`](https://github.com/ewowi/projectMM/blob/main/.github/workflows/ci.yml).
