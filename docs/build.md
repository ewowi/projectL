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

- [PlatformIO Core CLI](https://docs.platformio.org/en/latest/core/installation/) or PlatformIO IDE — requires Python 3.10–3.13 (see [PlatformIO Python version](#platformio-python-version) below)
- USB cable to flash

---

## PC Build

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build 2>&1 | tee build-logs/build-pc.log
```

### Run and capture output

The binary reads `modules.json` from its working directory. CMake copies `data/modules.json` to `build/modules.json`, so always run the binary **from the `build/` directory**:

```sh
cd build && ./projectMM 2>&1 | tee ../build-logs/run-pc.log
```

By default the binary runs quietly (no per-tick logging). Pass `--verbose` (or `-v`) to enable setup messages, health reports, and the timing table printed after every 1 000 ticks:

```sh
cd build && ./projectMM --verbose 2>&1 | tee ../build-logs/run-pc.log
```

Pass `--count N` to stop after exactly N ticks (calls teardown and saves state cleanly):

```sh
cd build && ./projectMM --verbose --count 1000 2>&1 | tee ../build-logs/run-pc.log
```

Expected verbose output:

```
projectMM hello
[ProducerLayer] setup 16x16
[SineEffectModule] setup freq=1.00 amp=1.00
[ConsumerLayer] setup 16x16 with 1 source(s)
[PreviewModule] setup
HEALTH module=SineEffectModule tick=1 checksum=98628
HEALTH module=PreviewModule tick=1 checksum=98628

Module                       ticks    avg ms    min ms    max ms   own fps
...
--- tick ---                  1000    ~0.0035                    ~282 000
```

The HTTP server starts on port 80 (PC: `http://0.0.0.0:80`). Open it in a browser to see the module control UI.

### Run tests and capture output

```sh
build/tests/tests 2>&1 | tee build-logs/run-tests.log
```

Expected output:

```
[doctest] test cases: 70 | 70 passed | 0 failed | 0 skipped
[doctest] assertions: 241 | 241 passed | 0 failed |
[doctest] Status: SUCCESS!
```

---

## ESP32 Build

### WiFi credentials

The firmware connects to WiFi. Credentials are kept out of the repo:

1. Copy the example file:
   ```sh
   cp src/wifi_config.h.example src/wifi_config.h
   ```
2. Edit `src/wifi_config.h` and fill in your SSID and password.

`src/wifi_config.h` is in `.gitignore` and will never be committed. The build falls back to a `"(no wifi_config.h)"` placeholder if the file is absent, so the firmware compiles in CI without credentials.

### Build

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

### PlatformIO Python version

PlatformIO requires Python 3.10–3.13. If your system Python is newer (e.g. Homebrew upgraded to 3.14+), `pio` will fail to install or run.

**Permanent fix — install PlatformIO via `pipx` with a pinned Python version:**

```sh
# Install pipx if needed
brew install pipx
pipx ensurepath

# Install PlatformIO using Python 3.12 (adjust path to match your install)
pipx install platformio --python $(which python3.12)
```

This puts `pio` back in your `PATH` in an isolated environment that will not be broken by future Homebrew Python upgrades. Verify with `pio --version`.

If you do not have Python 3.12 installed:
```sh
brew install python@3.12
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
  main.cpp                    Entry point (PC and ESP32, #ifdef ARDUINO)
  core/                       Module, StatefulModule, Scheduler, ModuleManager, TypeRegistry
  modules/                    Module implementations + ModuleRegistrations.cpp
data/
  modules.json                Runtime pipeline config (copied to build dir by CMake)
tests/
  test_phase1.cpp             Phase 1 doctest sanity check
  test_phase3.cpp             Channels array and first effect tests
  test_phase4.cpp             Layer and blending tests
  test_phase5.cpp             Memory/filesystem introspection tests
  test_phase6.cpp             Health check tests
  test_phase7.cpp             ModuleManager and StatefulModule tests
  test_phase8.cpp             Control schema + KvStore tests
  test_phase9.cpp             BrightnessModModule + multi-producer blending tests
  test_phase10.cpp            HTTP server REST API + schema category tests
src/
  frontend/
    index.html                Generic schema-driven control UI (single HTML file)
    frontend_bundle.h         Auto-generated C++ string literal (do not edit)
docs/
  modules/                    Per-module documentation pages
build-logs/                   Build and run logs (committed)
scripts/                      Helper scripts (hook install, flash-and-monitor)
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

---

## Footprint report

Every CI run appends an ESP32 flash/RAM report to the job summary. To run it locally:

```sh
# No baseline — shows current numbers only
python3 scripts/esp32_footprint.py --log build-logs/build-esp32.log

# With a baseline — shows delta (simulate what CI does on the second push)
echo '{"flash_bytes":651313,"flash_total":1310720,"ram_bytes":36716,"ram_total":327680}' \
  > /tmp/baseline.json
python3 scripts/esp32_footprint.py \
  --log build-logs/build-esp32.log \
  --baseline /tmp/baseline.json
```

In CI the baseline is cached automatically between runs. After the first push to `main` establishes the cache, every subsequent push or PR shows the delta versus the previous build. Budget caps and thresholds are in [Standards and Guidelines — Footprint Budgeting](standards-and-guidelines.md#footprint-budgeting).

Example output (first run, no baseline):

## ESP32 Footprint Report

| Metric | Used | Total | % used | Budget | Status |
|---|---|---|---|---|---|
| Flash | 677,325 B (661.5 KiB) | 1,310,720 B | 51.7% | 1024.0 KiB | ✅ within budget |
| Static RAM | 36,984 B (36.1 KiB) | 327,680 B | 11.3% | 64.0 KiB | ✅ within budget |

> No baseline found — this is the first recorded build.
> The current numbers will be saved as the new baseline.

Budget caps: Flash ≤ 1024.0 KiB, Static RAM ≤ 64.0 KiB. 🟡 near limit = > 90% of cap. Thresholds: `scripts/esp32_footprint.py`.
