# Developer Guide — Build

> How to build, run, and test projectMM from source on PC and ESP32.
> Architecture and design rationale is in [architecture.md](architecture.md); the development history is in [../development/](../development/index.md).

---

## First-time setup

Git hooks are installed automatically:

- **PC:** `cmake -B build/pc` (the configure step) installs the hooks.
- **ESP32:** `platformio run` installs the hooks via `scripts/install_hooks.py`.

The pre-commit hook stages any existing build and run logs before each commit, so logs travel with the code automatically. The build is never run by the hook — run it manually first, then commit.

If you need to install hooks without building (e.g. documentation-only work):

```sh
git config core.hooksPath .githooks
```

---

## Requirements

### PC (macOS / Linux / Windows)

- CMake ≥ 3.16
- A C++17-capable compiler (Clang, GCC, or MSVC)
- Git (used by CMake to download [doctest](https://github.com/doctest/doctest) at configure time)

### ESP32

- [PlatformIO Core CLI](https://docs.platformio.org/en/latest/core/installation/) — self-managed penv at `~/.platformio/penv/bin/pio`; requires Python 3.10–3.13 (see [below](#platformio-python-version))
- USB cable to flash

---

## PC workflow

### Build and test

```sh
scripts/build-pc.sh
```

This runs CMake configure + build, then the full doctest suite. Logs go to:

- `build-logs/build-pc.log` — compiler output
- `build-logs/run-pc-tests.log` — test results

Expected test output:

```
[doctest] test cases: 179 | 179 passed | 0 failed | 0 skipped
[doctest] Status: SUCCESS!
```

### Build, test, and run the server

```sh
scripts/build-pc.sh --run
```

Starts the HTTP server on port 80 after tests pass. Output goes to `build-logs/run-pc.log`.

Open `http://localhost:80` in a browser to use the module control UI.

### Run tests only (no build)

```sh
build/pc/tests/tests 2>&1 | tee build-logs/run-pc-tests.log
```

### Manual build steps

If you need to run steps individually:

```sh
cmake -B build/pc -DCMAKE_BUILD_TYPE=Release
cmake --build build/pc 2>&1 | tee build-logs/build-pc.log
build/pc/tests/tests 2>&1 | tee build-logs/run-pc-tests.log
```

### Run the PC server

Always run from the repo root so the server finds its state files:

```sh
build/pc/projectMM 2>&1 | tee build-logs/run-pc.log
```

Pass `--verbose` / `-v` to enable lifecycle and health logging:

```sh
build/pc/projectMM --verbose 2>&1 | tee build-logs/run-pc.log
```

Pass `--count N` to stop after N ticks (teardown + state save):

```sh
build/pc/projectMM --verbose --count 1000 2>&1 | tee build-logs/run-pc.log
```

Expected verbose output:

```
projectMM hello [pc]
[EffectsLayer] setup 16x16
[SineEffectModule] setup freq=1 amp=255
[DriverLayer] setup 16x16 with 1 source(s)
[PreviewModule] setup

Module                ticks    avg ms    min ms    max ms   fps
---                   1000    ~0.004                        ~250 000
```

---

## ESP32 workflow

### Board registry — `secrets/ports.json`

`secrets/ports.json` (gitignored) is the single source of truth for connected boards.
It is port-path-keyed and maintained by `scripts/discover-boards.sh`. Copy the template to get started:

```sh
cp secrets/ports.json.template secrets/ports.json
```

Key fields per entry:

| Field | Meaning |
|---|---|
| `_default` | Port used when no `--board` is given to flash scripts |
| `env` | PlatformIO environment name (e.g. `esp32s3_n16r8`) |
| `ip` | WiFi IP address — used by `log-esp32.sh` to fetch runtime info via REST |
| `firmware` | `"projectmm"` if confirmed, `"unknown"` if not yet flashed |
| `test` | `true` = include this board in `build-esp32.sh` / `test-esp32.sh` runs |
| `mac`, `device_name`, `ssid` | Populated automatically by `discover-boards.sh` |

Example:

```json
{
  "_default": "/dev/cu.usbmodem2021401",
  "/dev/cu.usbmodem2021401": {
    "env": "esp32s3_n16r8",
    "firmware": "projectmm",
    "test": true,
    "device_name": "MM-70BC",
    "ip": "192.168.1.156",
    "mac": "24:58:7C:DE:70:BC",
    "ssid": "MoonModules",
    "last_seen": "2026-04-17T21:37:03"
  },
  "/dev/cu.usbmodem11201": {
    "firmware": "unknown"
  }
}
```

### Discover connected boards

```sh
scripts/discover-boards.sh
```

Enumerates all USB serial ports via OS glob (`/dev/cu.usb*`, `/dev/cu.usbmodem*` on macOS; `/dev/ttyUSB*`, `/dev/ttyACM*` on Linux). Every port is added to `secrets/ports.json` — boards running projectMM are identified via their serial output; others are recorded as `firmware: "unknown"` inventory for future flashing.

```sh
scripts/discover-boards.sh --reset            # DTR-reset each device to capture the hello line
scripts/discover-boards.sh --timeout 20       # listen 20 s per port (default: 15 s)
scripts/discover-boards.sh --set-default      # update _default to first confirmed projectMM board
```

After flashing projectMM onto a new board, run with `--reset` to promote its entry from `firmware: "unknown"` to `firmware: "projectmm"` with full identity.

### Build

```sh
scripts/build-esp32.sh
```

Compiles firmware for every board where `"test": true` in `secrets/ports.json`. Build output goes to `build-logs/build-<env>.log` (overwritten on each run — no upload content). Pass `--board <env>` to target a single board:

```sh
scripts/build-esp32.sh --board esp32dev
```

### Collect runtime info

```sh
scripts/log-esp32.sh
```

Fetches `GET /api/system` from each board's WiFi IP (from `secrets/ports.json`) and saves the JSON response to `build-logs/run-<env>.log`. The response includes top-level system metrics from `SystemStatusModule` (fps, heap, temp, chip model, firmware version, PSRAM, FS) plus a compact per-module timing and health summary.

```sh
scripts/log-esp32.sh --board esp32s3_n16r8    # single board
scripts/log-esp32.sh --serial                  # capture serial output instead of REST
scripts/log-esp32.sh --serial --lines 300      # serial, 300 lines
```

Serial mode (`--serial`) is useful when a board is not yet on WiFi or does not have an IP in `ports.json`.

### Build, flash, and log — full workflow

```sh
scripts/test-esp32.sh
```

Orchestrates build + optional flash + optional log for all `test: true` boards:

```sh
scripts/test-esp32.sh                              # build only, all boards
scripts/test-esp32.sh --board esp32s3_n16r8        # build only, one board
scripts/test-esp32.sh --flash                      # build + flash all boards
scripts/test-esp32.sh --flash --log                # build + flash + REST log
scripts/test-esp32.sh --flash --log --serial       # build + flash + serial log
scripts/test-esp32.sh --board esp32dev --flash --log --port /dev/cu.usbserial-20213431
```

**Device state is preserved by default.** The LittleFS partition (which holds `modulemanager.json`, saved controls, etc.) is not touched unless `--flash-fs` is also given:

```sh
scripts/test-esp32.sh --flash --flash-fs           # firmware + FS — state wiped
```

### Flash a single board

```sh
scripts/flash-and-monitor.sh
```

Reads `_default` from `secrets/ports.json` to determine board and port. Flashes firmware only; device state is preserved. Build output is **not** written to the build log (flash-only step — use `build-esp32.sh` for clean build logs).

```sh
scripts/flash-and-monitor.sh --board esp32dev
scripts/flash-and-monitor.sh --board esp32s3_n16r8 --port /dev/cu.usbmodem2021401
scripts/flash-and-monitor.sh --board esp32dev --flash-fs   # also flash FS (wipes state)
scripts/flash-and-monitor.sh --board esp32dev --serial     # capture serial after flash
scripts/flash-and-monitor.sh --board esp32dev --serial --lines 300
```

**WiFi credential injection** — if `secrets/wifi.json` exists *and* `--flash-fs` is given, credentials are injected into the LittleFS image and flashed alongside the firmware in a single esptool pass:

```sh
cp secrets/wifi.json.template secrets/wifi.json
# edit with your SSID and password
scripts/flash-and-monitor.sh --board esp32s3_n16r8 --flash-fs
```

Without `secrets/wifi.json`, credentials can be entered at runtime via the web UI (connect to the AP `MM-XXXX`, open `http://4.3.2.1`).

### Chip detection

`flash-and-monitor.sh` automatically detects the chip type (`esp32`, `esp32s3`, `esp32p4`, …) from the PlatformIO board definition in `~/.platformio/boards/<board>.json`. The `--chip` flag passed to esptool is always correct for the target — no hardcoding.

### Resetting stale LittleFS state

Flashing new firmware does **not** clear the LittleFS partition. If the running binary loads stale state from a previous firmware version, use `--flash-fs` to wipe and re-flash the filesystem:

```sh
scripts/test-esp32.sh --flash --flash-fs
# or directly:
scripts/flash-and-monitor.sh --board esp32dev --flash-fs
```

Then re-add modules via the UI or REST API.

### PlatformIO IDE index rebuilding warning

Running `build-esp32.sh` or `test-esp32.sh` (which call `pio run` for one or more boards) triggers the PlatformIO VS Code extension's file watcher on `.pio/libdeps/`. When two boards compile back-to-back the watcher fires faster than the extension's debounce, producing:

```
Error: Multiple requests to rebuild the project index have been received!
Automatic index rebuilding process has been terminated for 10 minutes.
```

Fix: exclude `.pio/` from VS Code's file watcher in `.vscode/settings.json`:

```json
{
    "files.watcherExclude": {
        "**/.pio/**": true
    }
}
```

The extension still rebuilds IntelliSense from `compile_commands.json` after each compile — it just no longer reacts to every intermediate write during `pio run`.

---

## Live system tests

`scripts/live_tests.py` runs REST API integration tests against a running projectMM server — PC or ESP32 — with no USB cable required. Tests set up a known module pipeline, exercise it, and verify observable state via `GET /api/system`.

### Basic usage

```sh
# Against the local PC server (must already be running)
python3 scripts/live_tests.py

# Against an ESP32 over WiFi
python3 scripts/live_tests.py --host 192.168.1.234

# Run specific tests
python3 scripts/live_tests.py --tests test0_infrastructure,test1_ripples_pipeline

# Custom settle time (seconds to wait after each module add)
python3 scripts/live_tests.py --settle 1.5

# Custom output file
python3 scripts/live_tests.py --out build-logs/live-results-esp32dev.json
```

### Options

| Flag | Default | Meaning |
|---|---|---|
| `--host` | `localhost` | Target host (IP or hostname) |
| `--port` | `80` | HTTP port |
| `--tests` | all | Comma-separated list of test names to run |
| `--settle` | `1.0` | Seconds to wait after `add_module()` before asserting |
| `--out` | `build-logs/live-results.json` | JSON output path |

### Infrastructure protection

`delete_all_modules()` (called at the start of each test to ensure a clean slate) skips modules whose type is in `INFRA_TYPES`:

```python
INFRA_TYPES = {
    "NetworkModule", "SystemStatusModule", "WifiStaModule", "WifiApModule",
}
```

These modules are never deleted by the test suite, regardless of the target device.

### Test descriptions

| Test | Description |
|---|---|
| `test0_infrastructure` | Ensures all infrastructure modules are present; adds any that are missing. Runs first so subsequent tests can rely on SystemStatusModule health data. |
| `test1_ripples_pipeline` | Deletes all non-infra modules, then builds a fresh pipeline: EffectsLayer → RipplesEffect + DriverLayer + GridLayout. Verifies modules are present and RipplesEffect is producing non-zero checksums. |
| `test2_lines_added` | Adds a second EffectsLayer with a LinesEffect on top of the test1 pipeline. Verifies both effects are present. |
| `test3_resize_grid` | Resizes the GridLayout to 20×5 and verifies the dimensions are reflected in the module's health report. |

### Output

Results are written to `build-logs/live-results.json` (default) as a JSON object with top-level `device_info` and a `tests` array. Each test entry contains the test name, description, pass/fail status, and individual check results.

Device info collected per run: host, IP address, MAC address, firmware version, build date/time, platform version, chip model.

### Adding a new test

1. Define a function in `scripts/live_tests.py` that takes `(client: Client, r: R)`:

```python
def test4_brightness_modifier(client: Client, r: R):
    """Add a BrightnessModifier and verify it appears in the module list."""
    present = client.types_present()
    result = client.add_module("BrightnessModifier", "brightness1")
    time.sleep(r.settle)
    present = client.types_present()
    r.check("BrightnessModifier" in present, "BrightnessModifier present after add")
```

2. Register it in `main()`:

```python
runner.register(test4_brightness_modifier)
```

Tests run in registration order. The first line of the docstring becomes the test description in the JSON output.

---

## Log files

All logs live in `build-logs/` and are committed alongside the code by the pre-commit hook.

| File | Contents |
|---|---|
| `build-pc.log` | CMake configure + build output |
| `build-<env>.log` | PlatformIO compile output per board (overwritten each run; no flash output) |
| `run-pc-tests.log` | doctest results |
| `run-pc.log` | PC server output |
| `run-<env>.log` | ESP32 runtime snapshot — JSON from `GET /api/system`: system metrics (fps, heap, temp, chip, firmware) + per-module timing and health |
| `test-results.json` | Machine-readable doctest results (CI) |
| `live-results.json` | Live system test results — device info + per-test pass/fail from `live_tests.py` |
| `live-results-<env>.json` | Same, for a specific board environment |

---

## CI

GitHub Actions runs on every push to `main` and every pull request:

| Job | Runner | What it does |
|---|---|---|
| PC (macOS) | `macos-latest` | `build-pc.sh` — CMake build + doctest suite |
| ESP32 (`esp32dev`) | `ubuntu-latest` | PlatformIO compile; footprint in step summary |
| ESP32 (`esp32s3_n16r8`) | `ubuntu-latest` | PlatformIO compile; footprint in step summary |

See [`.github/workflows/ci.yml`](https://github.com/ewowi/projectMM/blob/main/.github/workflows/ci.yml).

---

## Footprint report

Every CI run appends an ESP32 flash/RAM report to the job summary. To run locally:

```sh
python3 scripts/esp32_footprint.py --log build-logs/build-esp32dev.log
```

Budget caps and thresholds are in [standards.md — Footprint Budgeting](standards.md#footprint-budgeting).

---

## PlatformIO Python version {#platformio-python-version}

PlatformIO requires Python 3.10–3.13. If your system Python is newer (e.g. Homebrew upgraded to 3.14+), the build will fail.

**Quick fix — prefix PATH with PlatformIO's own Python:**

```sh
PATH=~/.platformio/python3/bin:~/.platformio/penv/bin:$PATH platformio run
```

**Permanent fix — install PlatformIO via `pipx` with a pinned Python:**

```sh
brew install pipx && pipx ensurepath
brew install python@3.12
pipx uninstall platformio 2>/dev/null || true
pipx install --python $(which python3.12) platformio
```
