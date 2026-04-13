# projectMM — Build

> How to build and run projectMM from source. Architecture is in [architecture.md](architecture.md); the phased implementation plan is in [iterations.md](iterations.md#iteration-5--phased-plan).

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
| PC (macOS) | `macos-latest` | CMake build + doctest suite |
| ESP32 (`esp32dev`) | `ubuntu-latest` | PlatformIO compile |

See [`.github/workflows/ci.yml`](https://github.com/ewowi/projectMM/blob/main/.github/workflows/ci.yml).
