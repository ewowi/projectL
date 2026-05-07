# Developer Guide — Deploy

> How to build, run, flash, and test projectMM on PC and ESP32.
> Module runtime architecture is in [architecture.md](architecture.md); development history is in [../development/](../development/index.md).

---

## Overview

All build, flash, test, and summary steps live in `deploy/` as cross-platform Python scripts. No shell scripts, no Unix-only tools — the same commands work on macOS, Linux, and Windows.

```
deploy/
  _lib.py          — shared helpers: device selection, pio_paths(), load/save devicelist
  all.py           — full pipeline: build + unittest + flash + run + live tests + summarise
  build.py         — CMake (PC) or PlatformIO (ESP32) build
  unittest.py      — run doctest suite (PC only)
  flash.py         — flash firmware to ESP32 devices
  flashfs.py       — build and flash LittleFS filesystem
  run.py           — verify devices are responding (/api/system or serial)
  live_pc.py / live_esp32.py      — run live REST tests against all matched devices
  live.py    — REST test library and standalone test runner
  summarise.py     — parse all logs → docs/status/index.md
  devicelist.py    — scan USB ports and update devicelist.json
  wifi.py          — manage WiFi credentials in data/state/sta1.json

  build/           — build outputs (gitignored)
    pc/            — CMake build tree and binaries
    esp32/<env>/   — PlatformIO artifacts per environment
  flash/           — per-device flash logs
  run/             — per-device run logs
  live/            — per-device live test logs and JSON results
  test/            — unit test log and results JSON
```

---

## Architecture

### Data Flow

Each step owns its full output chain:

```
log file(s)  →  docs/status/<step>.md
```

Steps write their own `docs/status/*.md` directly after they run. No JSON intermediate between log and markdown. `summarise.py` reads all step md files from `docs/status/` and produces `docs/status/index.md` as a summary of summaries.

```
docs/status/build-pc-{plat}.md
docs/status/build-esp32-{env}.md
docs/status/codeanalysis.md
docs/status/test-results.md          ──┐
docs/status/run-pc-{plat}.md           │
docs/status/run-{env}-{mac_id}.md      ├──  summarise.py  →  docs/status/index.md
docs/status/flash-{env}-{mac_id}.md    │
docs/status/live-pc-{plat}.md          │
docs/status/live-{env}.md            ──┘
```

Each step's page is independently readable after that step runs, regardless of whether the full pipeline completed.

### Orchestrators

| Script | When to use | Steps |
|--------|-------------|-------|
| `buildToRun_pc.py` | Build + verify PC; no live tests (~30 s warm) | build pc, codeanalysis, unittest, run pc, summarise |
| `live_pc.py` | PC live tests only (requires prior build) | livetest pc, scenario baseline, summarise |
| `buildToRun_esp32.py` | Flash + verify connected devices; no live tests | build esp32, flash, run (mem), run (HTTP), summarise |
| `live_esp32.py` | ESP32 live tests only (requires prior flash) | livetest esp32, summarise |
| `all.py` | Full pipeline in sequence | buildToRun_pc, live_pc, buildToRun_esp32, live_esp32 |

MCP: `run_all_pc()`, `run_all_devices()`.

### Scenario Dual-Runner

Scenario files in `deploy/test/scenarios/*.json` are executed by two independent runners:

| Runner | File | Stack | Purpose |
|--------|------|-------|---------|
| C++ (in-process) | `tests/test_scenarios.cpp` | Direct `ModuleManager` calls, no HTTP | Verifies pipeline correctness and fps bounds |
| Python (REST) | `deploy/scenario.py` | Full HTTP REST API | Measures real heap; verifies API contract |

The same JSON files drive both runners. The C++ runner tests that the internal pipeline produces correct pixel output within frame-time bounds; the Python runner tests that the HTTP layer correctly wires and tears down modules and that heap usage matches expectations.

`scenario.py --compare-baseline` (step 2 of `live_pc.py`) stores fps measurements and warns on regression. Baseline lives in `deploy/test/scenarios/baseline.json` (gitignored).

Adding a scenario: write one JSON file; both runners pick it up automatically. Use `"measure": true` on steps where timing matters; use `"bounds"` for CI-enforced fps thresholds.

### Script Dependency Map

```
all.py
  buildToRun_pc.py
    build.py -target pc
    codeanalysis.py
    unittest.py
    run.py -type pc
    summarise.py
  live_pc.py
    live.py --host localhost          (server started/stopped by live_pc.py)
    scenario.py --compare-baseline   (warning-only, non-fatal)
    summarise.py
  buildToRun_esp32.py                (connected devices only)
    build.py -target <env>           (once per unique connected env)
    flash.py --connected
    run.py --connected --monitor --reset   (serial mem capture)
    run.py --connected               (HTTP verify)
    summarise.py
  live_esp32.py
    live.py --host <ip>              (once per test:true ESP32, in parallel)
    summarise.py
```

Shared library: `deploy/_lib.py` provides `pc_platform()`, `run_step()`, `select()`, `wait_for_esp32s()`, and device-list helpers used by all scripts above.

---

## Requirements

### PC (macOS / Linux)

- CMake ≥ 3.16
- A C++17-capable compiler (Clang or GCC)
- [uv](https://github.com/astral-sh/uv) (Python package manager, replaces bare `python3` for all deploy scripts)
- Git (used by CMake to download [doctest](https://github.com/doctest/doctest) at configure time)

### PC (Windows)

- CMake ≥ 3.16
- **[llvm-mingw](https://github.com/mstorsjo/llvm-mingw)** (UCRT variant, Clang 18+) — provides `clang++` and the UCRT runtime. MSVC is not supported.
- **[Ninja](https://ninja-build.org/)** — required as the CMake generator on Windows (single-config; binary lands at a predictable path).
- [uv](https://github.com/astral-sh/uv) (Python package manager)
- Git

Add `llvm-mingw/bin` and `ninja` to `PATH` before building. With [scoop](https://scoop.sh/):

```sh
scoop install llvm-mingw ninja
```

**Windows Long Path support (recommended, one-time):** PlatformIO's ESP32 framework generates very long include paths. Without Long Path support enabled, PlatformIO prints a warning and shortens paths automatically — the build still succeeds, but with a performance penalty. Enable it once to suppress the warning:

```powershell
# Run PowerShell as Administrator, then restart Windows
New-ItemProperty -Path 'HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem' `
  -Name 'LongPathsEnabled' -Value 1 -PropertyType DWORD -Force
```

### ESP32

- [PlatformIO Core CLI](https://docs.platformio.org/en/latest/core/installation/) — self-managed penv at `~/.platformio/penv/`; requires Python 3.10–3.13 (see [below](#platformio-python-version))
- USB cable to flash

---

## First-time setup

Git hooks are installed automatically on the first build:

- **PC:** `cmake -B deploy/build/pc` (the configure step) installs the hooks.
- **ESP32:** `platformio run` installs the hooks via `scripts/install_hooks.py`.

To install hooks without building (e.g. documentation-only work):

```sh
git config core.hooksPath .githooks
```

---

## Device registry — `deploy/devicelist.json`

`deploy/devicelist.json` (gitignored) is a JSON array listing all known devices. A template is committed; copy it to get started:

```sh
cp deploy/devicelist.json.template deploy/devicelist.json
```

Key fields per entry:

| Field | Meaning |
|---|---|
| `type` | `"pc"` or `"esp32"` |
| `device_name` | Human label (e.g. `"MM-70BC"`) |
| `ip` | WiFi/network IP (ESP32); `"localhost"` for PC |
| `port` | Serial port path (ESP32 only) |
| `mac` | MAC address (ESP32 only) |
| `env` | PlatformIO environment name (ESP32 only) |
| `test` | `true` = include in default `all.py` runs |
| `group` | Optional group name for `--group` filtering |

Scan USB serial ports and update the registry automatically:

```sh
uv run deploy/devicelist.py             # probe all ports, update last_seen
uv run deploy/devicelist.py --reset     # DTR-reset each device to capture hello line
uv run deploy/devicelist.py --timeout 10
```

Boards running projectMM are identified by the `projectMM hello device=MM-XXXX` serial line and promoted to `firmware: "projectmm"`. Unknown boards are recorded as inventory.

---

## Device selection

All deploy scripts accept `-<field> <value>` filters to select a subset of devices from `devicelist.json`:

```sh
uv run deploy/flash.py -type esp32              # all test:true ESP32 devices
uv run deploy/live_esp32.py -ip 192.168.1.234   # single device by IP
uv run deploy/live_esp32.py -env esp32s3_n16r8  # all test:true devices of this env
uv run deploy/run.py -device_name MM-70BC       # single device by name
```

Multiple flags AND together. No flags = all `test:true` devices.

---

## Pipeline scripts

| Script | What it does | Output |
|---|---|---|
| `uv run deploy/build.py -target pc` | CMake configure + build (auto-detects platform) | `deploy/build/pc/{platform}/` |
| `uv run deploy/build.py -target <env>` | PlatformIO build | `deploy/build/esp32/<env>/` |
| `uv run deploy/unittest.py` | Run doctest suite | `deploy/test/` |
| `uv run deploy/flash.py [-<field> <value>]` | Flash firmware to ESP32(s) | `deploy/flash/` |
| `uv run deploy/flashfs.py [--wifi]` | Build + flash LittleFS FS | `deploy/flash/` |
| `uv run deploy/run.py [-<field> <value>]` | Verify devices responding | `deploy/run/` |
| `uv run deploy/live_pc.py` | PC live REST tests (starts/stops server automatically) | `deploy/live/` |
| `uv run deploy/live_esp32.py [-<field> <value>]` | ESP32 live REST tests (devices must be running) | `deploy/live/` |
| `uv run deploy/summarise.py` | Parse all logs → markdown table | `docs/status/index.md` |
| `uv run deploy/all.py` | Full pipeline in one command | all of the above |

---

## PC workflow

### Build

```sh
uv run deploy/build.py -target pc
```

Runs CMake configure + build. On Windows, `build.py` selects Ninja automatically (`-G Ninja`). Output: `deploy/build/pc/{platform}/projectMM` (macOS/Linux) or `deploy/build/pc/windows/projectMM.exe` (Windows). Log: `deploy/build/pc/{platform}/build.log`.

### Run unit tests

```sh
uv run deploy/unittest.py
```

Runs `deploy/build/pc/{platform}/tests/tests[.exe]`, streams output to stdout and `deploy/test/run-tests.log`, and generates `docs/status/test-results.md` from the JSON results.

### Run the PC server manually

```sh
# macOS / Linux
deploy/build/pc/macos/projectMM --count 999999999   # run until Ctrl-C
deploy/build/pc/macos/projectMM --count 2000        # run ~2 s then exit cleanly
deploy/build/pc/macos/projectMM --verbose           # lifecycle + health logging

# Windows
deploy\build\pc\windows\projectMM.exe --count 999999999
```

Always run from repo root so the server finds its state files in `state/`.

### Verify the PC server

```sh
uv run deploy/run.py -type pc
```

Starts the binary, hits `/api/system`, stops it. Log: `deploy/run/run-pc-{platform}.log` (e.g. `run-pc-macos.log`, `run-pc-windows.log`).

### Run live tests against PC

```sh
uv run deploy/live_pc.py
```

Starts the binary, waits for it to be ready, runs `deploy/live.py --host localhost`, stops the binary. Log: `deploy/live/live-pc-{platform}.log`.

### Full PC pipeline

```sh
uv run deploy/all.py
```

---

## ESP32 workflow

### Build

```sh
uv run deploy/build.py -target esp32dev
uv run deploy/build.py -target esp32s3_n16r8
```

Calls PlatformIO, copies artifacts to `deploy/build/esp32/<env>/`, and writes `flash_args.json` (chip, offsets, baud). Log: `deploy/build/esp32/<env>/build.log`.

### Flash firmware

```sh
uv run deploy/flash.py                          # all test:true ESP32 devices
uv run deploy/flash.py -env esp32s3_n16r8       # all devices of this env
uv run deploy/flash.py -ip 192.168.1.234        # single device by IP
uv run deploy/flash.py -device_name MM-70BC     # single device by name
```

Reads `flash_args.json` produced by `build.py`, calls esptool directly with `flash-mode keep` and `flash-freq keep` (safe for qio_opi boards). Log: `deploy/flash/flash-<env>-MM-<last4>.log`.

### Flash LittleFS filesystem

```sh
uv run deploy/flashfs.py                        # all test:true ESP32 devices
uv run deploy/flashfs.py --wifi                 # verify WiFi creds in data/state/sta1.json first
```

Builds the LittleFS image via PlatformIO (once per env), then flashes it alongside firmware in a single esptool pass. Log: `deploy/flash/flashfs-<env>-MM-<last4>.log`.

> **Warning:** flashing LittleFS erases all device state (module list, saved controls).

**WiFi credentials:**

```sh
uv run deploy/wifi.py --ssid <ssid> --password <pw>   # writes data/state/sta1.json
uv run deploy/flashfs.py --wifi                        # verifies creds, then flashes
```

`data/state/sta1.json` is gitignored — credentials stay local. Without it, credentials can be entered at runtime via the web UI (connect to the AP `MM-XXXX`, open `http://4.3.2.1`).

### Verify ESP32 devices

```sh
uv run deploy/run.py                            # all test:true devices
uv run deploy/run.py -env esp32dev              # single env
```

Prefers HTTP `/api/system` if `ip` is set in devicelist; falls back to serial (pyserial). Log: `deploy/run/run-<env>-MM-<last4>.log`.

**Serial memory monitoring** (`--monitor`, `--reset`):

```sh
# Capture boot balance sheet from first byte: reset device, record 30 s
uv run deploy/run.py -device_name MM-70BC --monitor 30 --reset

# Watch for fragmentation warnings on a running device (no reset)
uv run deploy/run.py -device_name MM-70BC --monitor 60
```

`--monitor <seconds>` switches to time-based serial capture; each line is timestamped. `[MemBoot]` and `[MemLive]` lines are echoed live to the console and also written to a filtered `run-<env>-MM-<last4>-mem.log` alongside the full log.

`--reset` toggles DTR before capturing so `[MemBoot]` boot balance-sheet lines are recorded from the very start of boot. Omit `--reset` for routine monitoring of a running device — this captures `[MemLive]` fragmentation warnings without disturbing the device.

### Run live tests against ESP32

```sh
uv run deploy/live_esp32.py                     # all test:true ESP32 devices
uv run deploy/live_esp32.py -ip 192.168.1.234   # single device
```

Requires devices to be running (flash first with `buildToRun_esp32.py` if needed). Log: `deploy/live/live-<env>-MM-<last4>.log`.

### Resetting stale LittleFS state

Flashing new firmware does **not** clear the LittleFS partition. If the running binary loads stale state from a previous firmware version, use `flashfs.py` to wipe and re-flash:

```sh
uv run deploy/flashfs.py
```

Then re-add modules via the UI or REST API.

### PlatformIO IDE index rebuilding warning

Running `build.py` for multiple environments back-to-back triggers the PlatformIO VS Code extension's file watcher on `.pio/libdeps/`. Fix by excluding `.pio/` from VS Code's file watcher in `.vscode/settings.json`:

```json
{
    "files.watcherExclude": {
        "**/.pio/**": true
    }
}
```

---

## Full pipeline

```sh
uv run deploy/all.py
```

Chains four orchestrators in sequence:

1. `buildToRun_pc.py` — build pc, codeanalysis, unittest, run pc, summarise
2. `live_pc.py` — livetest pc (server lifecycle managed), scenario baseline, summarise
3. `buildToRun_esp32.py` — build esp32, flash (connected only), run mem+HTTP, summarise
4. `live_esp32.py` — livetest all test:true ESP32 devices in parallel, summarise

Each orchestrator writes its own `docs/status/*.md` pages and runs summarise. `all.py` produces a complete `docs/status/index.md` at each orchestrator boundary, so the table is always current even if a later step fails.

---

## Live system tests

`deploy/live.py` runs REST API integration tests against a running projectMM server — PC or ESP32 — with no USB cable required. Tests set up a known module pipeline, exercise it, and verify observable state via `GET /api/system`.

### Basic usage

```sh
# Against the local PC server (must already be running)
uv run deploy/live.py

# Against an ESP32 over WiFi
uv run deploy/live.py --host 192.168.1.234

# Run specific tests
uv run deploy/live.py --tests test0,test1

# Custom settle time (seconds to wait after each module add)
uv run deploy/live.py --settle 1.5

# Custom output file
uv run deploy/live.py --out deploy/live/live-results-esp32dev.json
```

### Options

| Flag | Default | Meaning |
|---|---|---|
| `--host` | `localhost` | Target host (IP or hostname) |
| `--port` | `80` | HTTP port |
| `--tests` | all | Comma-separated list of test names to run |
| `--settle` | `0.5` | Seconds to wait after each setup step before asserting |
| `--out` | *(none)* | Path to write JSON results |

### Infrastructure protection

`delete_all_modules()` skips modules whose type is in `INFRA_TYPES`:

```python
INFRA_TYPES = {
    "NetworkModule", "SystemStatusModule", "WifiStaModule", "WifiApModule",
}
```

These modules are never deleted by the test suite — deleting them would leave an ESP32 unreachable after a reboot.

### Test descriptions

| Test | Description |
|---|---|
| `test0` | Ensures all infrastructure modules are present; adds any that are missing. Runs first so subsequent tests can rely on SystemStatusModule health data. |
| `test1` | Deletes all non-infra modules, then builds a fresh pipeline: DriverLayer + GridLayout + EffectsLayer + RipplesEffectModule. Verifies modules are present and RipplesEffect is producing non-zero checksums. |
| `test2` | Adds a second EffectsLayer with LinesEffectModule. Verifies both effects run simultaneously and the driver blends them. |
| `test3` | Resizes GridLayout (depth 1→5, width 10→20) and verifies the pipeline resizes without crashing. Checksums must change as the pixel space grows. |

### Adding a new test

1. Define a function in `deploy/live.py`:

```python
def test4_my_test(client: Client, r: R, settle_s: float):
    """Short description shown in summary output."""
    result = client.add_module("MyModule", "mymod1")
    r.check(result.get("ok"), "MyModule added")
    time.sleep(settle_s)
    mods = client.modules()
    r.check("mymod1" in mods, "mymod1 present")
```

2. Register it in `main()`:

```python
runner.register("test4", test4_my_test)
```

Tests run in registration order. The first line of the docstring becomes the description in JSON results.

---

## Log files

All logs live under `deploy/` (gitignored by default, staged by pre-commit hook for committed runs):

| Path | Contents |
|---|---|
| `deploy/build/pc/{platform}/build.log` | CMake configure + build output (`platform` = `macos` / `windows` / `linux`) |
| `deploy/build/esp32/<env>/build.log` | PlatformIO compile output per environment |
| `deploy/test/run-tests.log` | doctest output |
| `deploy/test/test-results.json` | Internal doctest results (C++ runner artifact; gitignored) |
| `deploy/run/run-pc-{platform}.log` | PC `/api/system` response (`platform` = `macos` / `windows` / `linux`) |
| `deploy/run/run-<env>-MM-<last4>.log` | ESP32 `/api/system` response or serial snapshot |
| `deploy/run/run-<env>-MM-<last4>-mem.log` | Filtered `[MemBoot]`/`[MemLive]` lines only (created by `--monitor`) |
| `deploy/flash/flash-<env>-MM-<last4>.log` | esptool flash output per device |
| `deploy/flash/flashfs-<env>-MM-<last4>.log` | esptool LittleFS flash output per device |
| `deploy/live/live-pc-{platform}.log` | PC server output + live test log |
| `deploy/live/live-<env>-MM-<last4>.log` | Live test log per ESP32 device |
| `deploy/live/live-results-*.json` | Live test JSON results (internal artifact; gitignored) |
| `docs/status/*.md` | Per-step status pages written directly by each deploy script |
| `docs/status/index.md` | Markdown table: all devices × all steps (served by mkdocs) |

---

## CI

GitHub Actions runs on every push to `main` and every pull request (`.github/workflows/ci.yml`):

| Job | Runner | What it does |
|---|---|---|
| PC (macOS) | `macos-latest` | CMake + Clang build, doctest suite, run verification |
| PC (Windows) | `windows-latest` | CMake + llvm-mingw/Clang build, doctest suite (Ninja generator) |
| ESP32 (`esp32dev`) | `ubuntu-latest` | PlatformIO compile + footprint report |
| ESP32 (`esp32s3_n16r8`) | `ubuntu-latest` | PlatformIO compile + footprint report |

CI artifacts (uploaded on every run): `deploy/` directory containing build logs, test results, and run output.

---

## Footprint report

Every CI run appends an ESP32 flash/RAM report to the job summary. To run locally:

```sh
uv run scripts/esp32_footprint.py --log deploy/build/esp32/esp32dev/build.log
```

Budget caps and thresholds are in [standards.md — Footprint Budgeting](standards.md#footprint-budgeting).

→ [Memory and Filesystem test coverage](../status/test-results.md#memory-and-filesystem) — `MemoryStats` filesystem stats, heap sanity checks, consistent snapshots across multiple calls.

---

## PlatformIO Python version {#platformio-python-version}

PlatformIO requires Python 3.10–3.13. If your system Python is newer (e.g. Homebrew upgraded to 3.14+), the build will fail.

The `deploy/build.py` script automatically prepends PlatformIO's own Python to the PATH before invoking `pio`, so it works correctly regardless of system Python version.

If you need to invoke `pio` directly from a shell:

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
