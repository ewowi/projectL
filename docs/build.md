# projectMM — Build

> How to build and run projectMM from source. Architecture is in [architecture.md](architecture.md); the development history is in [development/](development/index.md).

---

## First-time setup

Git hooks are installed automatically:

- **PC:** `cmake -B build/pc` (the configure step) installs the hooks.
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
cmake -B build/pc -DCMAKE_BUILD_TYPE=Release
cmake --build build/pc 2>&1 | tee build-logs/build-pc.log
```

### Run and capture output

On first boot the binary starts with an empty module list. Use `POST /api/modules` (REST) or the frontend UI to add modules; the running configuration is persisted to `state/modulemanager.json` automatically. Always run the binary **from the `build/pc/` directory** so state files land in `build/pc/state/`:

```sh
cd build/pc && ./projectMM 2>&1 | tee ../../build-logs/run-pc.log
```

By default the binary runs quietly (no per-tick logging). Pass `--verbose` (or `-v`) to enable setup messages, health reports, and the timing table printed after every 1 000 ticks:

```sh
cd build/pc && ./projectMM --verbose 2>&1 | tee ../../build-logs/run-pc.log
```

Pass `--count N` to stop after exactly N ticks (calls teardown and saves state cleanly):

```sh
cd build/pc && ./projectMM --verbose --count 1000 2>&1 | tee ../../build-logs/run-pc.log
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
build/pc/tests/tests 2>&1 | tee build-logs/run-tests.log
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

WiFi credentials are configured at runtime via the UI — no compile-time file needed. After flashing:

1. Connect to the device's AP (`MM-XXXX` where `XXXX` is the last 4 chars of the MAC)
2. Open `http://4.3.2.1` in a browser
3. Enter SSID and password in the `WifiStaModule` card

Credentials are stored in LittleFS (`state/wifistamodule_*.json`) and survive reflashing. CI builds require no credentials — the firmware compiles and boots without them.

### Build

```sh
~/.platformio/penv/bin/pio run 2>&1 | tee build-logs/build-esp32.log
grep -E "^(RAM|Flash):" build-logs/build-esp32.log
```

These numbers grow as Modules are added. The CI step summary shows them on every run for easy tracking.

### Flash and run on a device

Connect your ESP32 via USB, then:

```sh
scripts/flash-and-monitor.sh                               # auto-detect port, capture 200 lines
scripts/flash-and-monitor.sh /dev/cu.usbserial-20213431       # specify port, capture 200 lines
scripts/flash-and-monitor.sh /dev/cu.usbserial-20213431 300   # specify port and line count
```

This flashes the firmware and saves the serial output to `build-logs/run-esp32.log`, which the pre-commit hook will stage automatically on your next commit.

> **Note:** `flash-and-monitor.sh` auto-detects the upload port. If it picks the wrong one, pass the port explicitly as the first argument.

To flash and monitor interactively (VS Code / PlatformIO IDE style), use two separate steps:

```sh
# Step 1 — flash only (matches what VS Code "Upload" does)
~/.platformio/penv/bin/pio run --environment esp32dev --target upload --upload-port /dev/cu.usbserial-XXXXX

# Step 2 — capture serial output (pio device monitor requires an interactive TTY;
#           use the platformio Python directly for scripted/log capture use)
/Users/ewoud/.local/pipx/venvs/platformio/bin/python3 - <<'EOF'
import serial, time
with serial.Serial('/dev/cu.usbserial-XXXXX', 115200, timeout=1) as s:
    s.setDTR(False); s.setRTS(True); time.sleep(0.1)
    s.setRTS(False); time.sleep(0.1)
    s.reset_input_buffer()
    deadline = time.time() + 15
    while time.time() < deadline:
        line = s.readline()
        if line:
            print(line.decode('utf-8', errors='replace').rstrip(), flush=True)
EOF
```

> **Why not `pio run --target upload --target monitor` together?**
> Combining both targets in one `pio run` invocation works in some environments but fails when the system Python is outside PlatformIO's 3.10–3.13 range (e.g. Homebrew upgraded to 3.14+). Splitting flash and monitor avoids the version check on the monitor step.
>
> **Why not `pio device monitor`?**
> `pio device monitor` requires an interactive TTY and fails with `termios.error: (19, Operation not supported)` in non-interactive shells (CI, Claude Code, background scripts). The `python3 -c serial` approach works in all contexts.

### Resetting stale LittleFS state

Flashing new firmware does **not** clear the LittleFS filesystem partition. If `state/modulemanager.json` was written by an older firmware (e.g. before `parent_id` was introduced, or after a schema change), the running binary will load that stale file and behave unexpectedly.

**Symptom:** modules appear without `parent_id`, hierarchy is wrong, or the UI shows modules from a previous session that no longer exist in the code.

**Fix:** upload a blank LittleFS image to wipe all state files, then re-add modules via REST.

1. Ensure `data/` contains only `.gitkeep` (no JSON files) — this is the repo default.
2. Upload a blank filesystem image:
   ```sh
   ~/.platformio/penv/bin/pio run \
     --target uploadfs \
     --environment esp32dev \
     --upload-port /dev/cu.usbserial-XXXXX
   ```
   PlatformIO builds a 1-2 KB compressed LittleFS image from the empty `data/` directory and writes it to the filesystem partition. All existing `state/` files on the device are erased.
3. Flash the firmware (if not already done):
   ```sh
   scripts/flash-and-monitor.sh /dev/cu.usbserial-XXXXX
   ```
4. Re-add modules via REST:
   ```sh
   curl -X POST http://<device-ip>/api/modules \
     -H 'Content-Type: application/json' \
     -d '{"type":"ProducerLayer","id":"producer1","props":{"width":16,"height":16}}'
   # repeat for each module
   ```
   Or use the frontend UI at `http://<device-ip>/`.

> **When to do this:** when upgrading firmware on a device that already has state files from an older firmware version — e.g. a schema change, renamed field, or you simply want a clean slate. A **brand-new ESP32** does not need this step; LittleFS is formatted automatically on first boot and the module list starts empty.

### PlatformIO Python version

PlatformIO requires Python 3.10–3.13. If your system Python is newer (e.g. Homebrew upgraded to 3.14+), the build will fail with:

```
ERROR: Python version must be between 3.10 and 3.13.
Current Python version: 3.14.3
```

**Quick fix for scripted / Claude Code bash builds — prefix PATH with PlatformIO's own Python:**

```sh
PATH=~/.platformio/python3/bin:~/.platformio/penv/bin:$PATH platformio run
```

PlatformIO ships Python 3.11 at `~/.platformio/python3/bin`. Prepending it to `PATH` makes any subprocess (including the IDF component resolver) see Python 3.11 instead of the system 3.14, without changing your shell permanently.

**Permanent fix — install PlatformIO via `pipx` with a pinned Python version:**

```sh
# Install pipx if needed
brew install pipx
pipx ensurepath

# Install Python 3.12 (if not already installed)
brew install python@3.12

# Install PlatformIO using Python 3.12
pipx uninstall platformio 2>/dev/null || true
pipx install --python $(which python3.12) platformio
```

This creates an isolated environment that uses Python 3.12 and won't be broken by future Homebrew Python upgrades.

**To build and run on ESP32:** Always activate the pipx venv before running platformio commands:

```sh
source /Users/ewoud/.local/pipx/venvs/platformio/bin/activate
platformio run  # build

# Or for flash + monitor:
scripts/flash-and-monitor.sh
```

Verify with `pio --version` — it should report Python 3.12.x in the venv.

---

## Log files

All logs live in `build-logs/` and are committed alongside the code so the history of build output and run output is visible in git.

| File | Contents | Captured by |
|---|---|---|
| `build-pc.log` | CMake PC build output | `cmake --build build/pc ... \| tee` |
| `build-esp32.log` | PlatformIO build + RAM/Flash footprint | `platformio run \| tee` |
| `run-pc.log` | PC runtime output (timing table) | `build/pc/projectMM \| tee` |
| `run-tests.log` | doctest results (all test cases + assertions) | `build/pc/tests/tests \| tee` |
| `run-esp32.log` | ESP32 serial output | `scripts/flash-and-monitor.sh` |

The pre-commit hook stages whichever of these exist before each commit.

---

## Project layout

```
src/
  main.cpp                    Entry point (PC and ESP32, #ifdef ARDUINO)
  core/                       Module, StatefulModule, Scheduler, ModuleManager, TypeRegistry
  modules/                    Module implementations + ModuleRegistrations.cpp
tests/
  test_scheduler.cpp          Scheduler, Module lifecycle (Release 1, Sprint 2)
  test_sine_effect.cpp        SineEffectModule, PreviewModule (Release 1, Sprint 4)
  test_layers.cpp             ProducerLayer, ConsumerLayer, blending (Release 1, Sprint 5)
  test_memory_stats.cpp       Memory and filesystem introspection (Release 1, Sprint 6a)
  test_health_checks.cpp      Health check reporting (Release 1, Sprint 6b)
  test_module_manager.cpp     ModuleManager, TypeRegistry, StatefulModule (Release 1, Sprint 7)
  test_controls_and_kv.cpp    Control schema, addControl, setControl, KvStore (Release 1, Sprint 8a)
  test_brightness_mod.cpp     BrightnessModModule, multi-producer blending (Release 1, Sprint 8b)
  test_http_server.cpp        HTTP server, REST API, embedded frontend (Release 1, Sprint 9)
  test_websocket.cpp          WebSocket state push, binary pixel frames (Release 1, Sprint 10)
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
