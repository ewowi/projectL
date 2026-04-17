# Developer Guide — Build

> How to build and run projectMM from source. Architecture and design rationale is in [architecture.md](architecture.md); the development history is in [../development/](../development/index.md).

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

# Step 2 — capture serial output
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

> **Why not `pio device monitor`?**
> `pio device monitor` requires an interactive TTY and fails with `termios.error: (19, Operation not supported)` in non-interactive shells. The `python3 -c serial` approach works in all contexts.

### Resetting stale LittleFS state

Flashing new firmware does **not** clear the LittleFS filesystem partition. If `state/modulemanager.json` was written by an older firmware, the running binary will load that stale file and behave unexpectedly.

**Symptom:** modules appear without `parent_id`, hierarchy is wrong, or the UI shows modules from a previous session.

**Fix:** upload a blank LittleFS image to wipe all state files.

1. Ensure `data/` contains only `.gitkeep` (no JSON files).
2. Upload a blank filesystem image:
   ```sh
   ~/.platformio/penv/bin/pio run \
     --target uploadfs \
     --environment esp32dev \
     --upload-port /dev/cu.usbserial-XXXXX
   ```
3. Flash the firmware and re-add modules via REST or the frontend UI.

### PlatformIO Python version {#platformio-python-version}

PlatformIO requires Python 3.10–3.13. If your system Python is newer (e.g. Homebrew upgraded to 3.14+), the build will fail.

**Quick fix — prefix PATH with PlatformIO's own Python:**

```sh
PATH=~/.platformio/python3/bin:~/.platformio/penv/bin:$PATH platformio run
```

**Permanent fix — install PlatformIO via `pipx` with a pinned Python version:**

```sh
brew install pipx && pipx ensurepath
brew install python@3.12
pipx uninstall platformio 2>/dev/null || true
pipx install --python $(which python3.12) platformio
```

---

## Log files

All logs live in `build-logs/` and are committed alongside the code.

| File | Contents |
|---|---|
| `build-pc.log` | CMake PC build output |
| `build-esp32.log` | PlatformIO build + RAM/Flash footprint |
| `run-pc.log` | PC runtime output (timing table) |
| `run-tests.log` | doctest results |
| `run-esp32.log` | ESP32 serial output |

---

## CI

GitHub Actions runs on every push to `main` and every pull request:

| Job | Runner | What it does |
|---|---|---|
| PC (macOS) | `macos-latest` | CMake build → run binary → run tests |
| ESP32 (`esp32dev`) | `ubuntu-latest` | PlatformIO compile; build log in step summary |

See [`.github/workflows/ci.yml`](https://github.com/ewowi/projectMM/blob/main/.github/workflows/ci.yml).

---

## Footprint report

Every CI run appends an ESP32 flash/RAM report to the job summary. To run locally:

```sh
python3 scripts/esp32_footprint.py --log build-logs/build-esp32.log
```

Budget caps and thresholds are in [standards.md — Footprint Budgeting](standards.md#footprint-budgeting).
