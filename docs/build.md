# projectMM — Build

> How to build and run projectMM from source. Architecture is in [architecture.md](architecture.md); the phased implementation plan is in [iterations.md](iterations.md#iteration-5--phased-plan).

---

## First-time setup

Git hooks are installed automatically:

- **PC:** `cmake -B build` (the configure step) installs the hooks.
- **ESP32:** `platformio run` installs the hooks via `scripts/install_hooks.py`.

The pre-commit hook stages any existing `build-pc.log` and `build-esp32.log` before each commit, so build logs travel with the code without any extra steps. The build itself is never run by the hook — run it manually first, then commit.

If you need to install the hooks without building (e.g. documentation-only work):

```sh
git config core.hooksPath .githooks
```

---

## Requirements

### PC (macOS / Linux / Windows)

- CMake ≥ 3.16
- A C++17-capable compiler (Clang, GCC, or MSVC)
- Git (used by CMake's FetchContent to download [doctest](https://github.com/doctest/doctest) at configure time)

### ESP32 (`esp32dev`)

- [PlatformIO Core CLI](https://docs.platformio.org/en/latest/core/installation/) or PlatformIO IDE
- USB cable to flash

---

## PC Build

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/projectMM
```

Expected output:

```
projectMM hello
```

### Run tests

```sh
cd build && ctest --output-on-failure
```

### Capture build log locally

```sh
cmake --build build 2>&1 | tee build-logs/build-pc.log
```

---

## ESP32 Build

```sh
platformio run
```

To flash and monitor:

```sh
platformio run --target upload
platformio device monitor
```

Expected serial output:

```
projectMM hello
```

### Capture build log and footprint locally

```sh
platformio run 2>&1 | tee build-logs/build-esp32.log
grep -E "^(RAM|Flash):" build-logs/build-esp32.log
```

Expected footprint output (phase 1 baseline):

```
RAM:   [          ]   4.2% (used 13724 bytes from 327680 bytes)
Flash: [=         ]  10.9% (used 142569 bytes from 1310720 bytes)
```

These numbers grow as Modules are added. The CI footprint summary (visible in each GitHub Actions run under the ESP32 job's summary tab) lets you track changes over time without flashing hardware.

---

## Project layout

```
src/
  main.cpp          Entry point (PC and ESP32, #ifdef ARDUINO)
  core/             Module runtime — scheduler, registry (phase 2+)
  modules/          Module implementations (phase 3+)
  frontend/         Static HTML/CSS/JS frontend (phase 4+)
tests/
  test_phase1.cpp   Phase 1 doctest sanity check
  test_phase2.cpp   Module lifecycle tests (phase 2+)
docs/
  modules/          Per-module documentation pages
```

---

## CI

GitHub Actions runs on every push to `main` and every pull request:

| Job | Runner | What it does |
|---|---|---|
| PC (macOS) | `macos-latest` | CMake build + doctest suite; full build log in step summary and as artifact |
| ESP32 (`esp32dev`) | `ubuntu-latest` | PlatformIO compile; full build log in step summary and as artifact (diff between runs shows new source files and footprint changes) |

See [`.github/workflows/ci.yml`](https://github.com/ewowi/projectMM/blob/main/.github/workflows/ci.yml).
