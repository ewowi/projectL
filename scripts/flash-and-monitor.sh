#!/bin/bash
# flash-and-monitor.sh — build, flash, and capture serial output for one ESP32 board.
#
# Usage: scripts/flash-and-monitor.sh [--board <env>] [--port <dev>] [--lines <n>] [--flash-fs] [--help]
#
#   --board <env>    PlatformIO environment to build and flash
#                    (default: "default" key in secrets/ports.json, else esp32dev)
#   --port  <dev>    Serial port
#                    (default: board's entry in secrets/ports.json, else auto-detect)
#   --lines <n>      Serial lines to capture after boot (default: 200)
#   --flash-fs       Also build and flash the LittleFS filesystem image.
#                    WARNING: this erases all state on the device (modulemanager.json,
#                    saved controls, etc.). Omit to preserve device state.
#   --help           Print this message and exit
#
# WiFi credential injection:
#   If secrets/wifi.json exists (gitignored) AND --flash-fs is given, WiFi
#   credentials are written to data/state/sta1.json and the LittleFS image is
#   flashed together with the firmware in a single esptool pass — avoiding the
#   re-bootloader issue on ESP32-S3 USB-CDC boards.
#   See secrets/wifi.json.template for the format.
#
# Prerequisite: PlatformIO self-managed penv at ~/.platformio/penv/bin/pio
#   (provides pio + Python with pyserial — no separate Python install needed)
#
# Log files:
#   build-logs/build-<board>.log   build + flash output
#   build-logs/run-<board>.log     serial monitor capture
#
# Examples:
#   scripts/flash-and-monitor.sh
#   scripts/flash-and-monitor.sh --board esp32s3_n16r8 --port /dev/cu.usbmodem2021401

set -o pipefail  # esptool exit code survives the | tee pipe

PORT=""
LINES=200
BOARD=""
FLASH_FS=0

print_help() {
    sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
}

while [ $# -gt 0 ]; do
    case "$1" in
        --board)    BOARD="$2"; shift 2 ;;
        --port)     PORT="$2";  shift 2 ;;
        --lines)    LINES="$2"; shift 2 ;;
        --flash-fs) FLASH_FS=1; shift   ;;
        --help|-h)  print_help ;;
        # Legacy positional args for backward compat.
        /dev/*) PORT="$1"; shift ;;
        [0-9]*) LINES="$1"; shift ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

# ── Prerequisite check (Python needed for ports.json lookup below) ─────────
PYEXE="${HOME}/.platformio/penv/bin/python"
if ! command -v "$PYEXE" > /dev/null 2>&1; then
    echo "ERROR: PlatformIO penv Python not found at: ${PYEXE}" >&2
    echo "  Reinstall PlatformIO to restore the penv." >&2
    exit 1
fi

# ── Resolve BOARD and PORT defaults from secrets/ports.json ───────────────
PORTS_DEFAULTS=$("$PYEXE" - "$BOARD" "$PORT" <<'PYEOF'
import sys, json, os
board = sys.argv[1]
port  = sys.argv[2]
ports = {}
if os.path.exists("secrets/ports.json"):
    try:
        with open("secrets/ports.json") as f:
            ports = json.load(f)
    except Exception:
        pass

entries = {k: v for k, v in ports.items() if isinstance(v, dict)}

if not board and not port:
    # Use _default port; derive board (env) from its entry.
    port  = ports.get("_default", "")
    board = entries.get(port, {}).get("env", "esp32dev") if port else "esp32dev"
elif board and not port:
    # Find the port whose entry has matching env.
    for path, e in entries.items():
        if e.get("env") == board:
            port = path
            break
elif port and not board:
    board = entries.get(port, {}).get("env", "esp32dev")

if not board:
    board = "esp32dev"
print(board)
print(port)
PYEOF
)
BOARD=$(echo "$PORTS_DEFAULTS" | sed -n '1p')
PORT=$(echo  "$PORTS_DEFAULTS" | sed -n '2p')

BUILD_LOG="build-logs/build-${BOARD}.log"
RUN_LOG="build-logs/run-${BOARD}.log"

# ── Prerequisite check (PIO) ───────────────────────────────────────────────
PIO="${HOME}/.platformio/penv/bin/pio"
if ! command -v "$PIO" > /dev/null 2>&1; then
    echo "ERROR: PlatformIO penv not found at: ${PIO}" >&2
    echo "  Install: curl -fsSL https://raw.githubusercontent.com/platformio/platformio-core-installer/master/get-platformio.py | python3" >&2
    exit 1
fi

ESPTOOL="${HOME}/.platformio/packages/tool-esptoolpy/esptool.py"
BOOT_APP0="${HOME}/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"

mkdir -p build-logs

# ── Build firmware ─────────────────────────────────────────────────────────
echo "==> build [$BOARD]" >&2
"$PIO" run --environment "$BOARD" 2>&1 | tee "$BUILD_LOG" >&2

# ── WiFi credential injection (optional, only when --flash-fs given) ──────
WIFI_SECRET="secrets/wifi.json"
INJECT_WIFI=0
if [ "$FLASH_FS" = "1" ] && [ -f "$WIFI_SECRET" ]; then
    INJECT_WIFI=1
    echo "==> injecting WiFi credentials from $WIFI_SECRET" >&2
    mkdir -p data/state
    "$PYEXE" - <<PYEOF
import json
with open("$WIFI_SECRET") as f:
    c = json.load(f)
ssid     = c.get("ssid", "")
password = c.get("password", "")
with open("data/state/sta1.json", "w") as f:
    json.dump({"ssid": ssid, "password": password}, f)
print(f"  ssid: {ssid or '(empty)'}", flush=True)
PYEOF
    echo "==> build LittleFS image [$BOARD]" >&2
    "$PIO" run --environment "$BOARD" --target buildfs \
        2>&1 | tee -a "$BUILD_LOG" >&2 \
        || { echo "LittleFS build failed" >&2; exit 1; }
fi

# ── Flash ──────────────────────────────────────────────────────────────────
if [ "$INJECT_WIFI" = "1" ] && [ -f "$ESPTOOL" ] && [ -f "$BOOT_APP0" ]; then
    # Detect chip type from the PlatformIO board definition for this env.
    # Primary: reads ~/.platformio/boards/<board>.json → build.mcu.
    # Fallback: scans the env name for known chip substrings; defaults to esp32.
    CHIP=$("$PYEXE" - "$BOARD" <<'PYEOF'
import sys, json, os, configparser
board_env = sys.argv[1]
cfg = configparser.ConfigParser()
cfg.read("platformio.ini")
section = f"env:{board_env}"
board_id = cfg.get(section, "board", fallback="") if cfg.has_section(section) else ""
if board_id:
    board_json = os.path.expanduser(f"~/.platformio/boards/{board_id}.json")
    if os.path.exists(board_json):
        with open(board_json) as f:
            mcu = json.load(f).get("build", {}).get("mcu", "")
        if mcu:
            print(mcu); sys.exit(0)
name = board_env.lower()
for chip in ("esp32s3", "esp32s2", "esp32c3", "esp32c6", "esp32p4", "esp32h2"):
    if chip in name:
        print(chip); sys.exit(0)
print("esp32")
PYEOF
)
    echo "==> detected chip: $CHIP" >&2

    FS_BIN=".pio/build/${BOARD}/littlefs.bin"
    FW_BIN=".pio/build/${BOARD}/firmware.bin"
    BL_BIN=".pio/build/${BOARD}/bootloader.bin"
    PT_BIN=".pio/build/${BOARD}/partitions.bin"

    # Read partition offsets from the board's partition CSV.
    FS_OFFSET=$("$PYEXE" - "$BOARD" <<'PYEOF'
import sys, csv, os, re
board = sys.argv[1]
csv_path = f"partitions/{board}.csv"
if not os.path.exists(csv_path):
    print("0x810000")  # fallback
    sys.exit(0)
with open(csv_path) as f:
    for row in csv.reader(r for r in f if not r.startswith('#')):
        row = [c.strip() for c in row]
        if len(row) >= 5 and row[2] in ('spiffs', 'littlefs', 'fat'):
            print(row[3]); sys.exit(0)
        if len(row) >= 5 and row[1] == 'data' and row[2] not in ('nvs', 'ota', 'coredump'):
            print(row[3]); sys.exit(0)
print("0x810000")
PYEOF
)

    # Bootloader offset is chip-dependent (matches arduino-esp32 pioarduino-build.py):
    #   esp32 / esp32s2 → 0x1000
    #   esp32p4 / esp32c5 → 0x2000
    #   esp32s3 / esp32c3 / etc. → 0x0000
    case "$CHIP" in
        esp32|esp32s2) BL_OFFSET="0x1000" ;;
        esp32p4|esp32c5) BL_OFFSET="0x2000" ;;
        *) BL_OFFSET="0x0000" ;;
    esac

    # Single-pass flash: LittleFS + bootloader + partitions + firmware in one
    # esptool connection.  --no-stub lets the ROM bootloader handle large partition
    # erases without stub-session timeout (needed for S3 8 MB LittleFS).
    # --before default-reset works on both USB-CDC (S3) and UART-bridge (esp32)
    # boards, avoiding the "no-reset" two-pass complexity.
    echo "==> flash LittleFS + firmware [$BOARD${PORT:+ on $PORT}] (no-stub, BL=$BL_OFFSET)" >&2
    "$PYEXE" "$ESPTOOL" \
        --chip "$CHIP" \
        ${PORT:+--port "$PORT"} \
        --baud 460800 \
        --before default-reset \
        --after hard-reset \
        --no-stub \
        write-flash --flash-mode keep --flash-freq keep --flash-size detect \
        "$FS_OFFSET"  "$FS_BIN" \
        "$BL_OFFSET"  "$BL_BIN" \
        0x8000        "$PT_BIN" \
        0xe000        "$BOOT_APP0" \
        0x10000       "$FW_BIN" \
        2>&1 | grep -v "Writing at" | tee -a "$BUILD_LOG" >&2 \
        || { echo "Flash failed" >&2; exit 1; }
else
    # No WiFi injection — use PlatformIO's standard upload.
    echo "==> flash firmware [$BOARD${PORT:+ on $PORT}]" >&2
    "$PIO" run --environment "$BOARD" --target upload ${PORT:+--upload-port "$PORT"} \
        2>&1 | tee -a "$BUILD_LOG" >&2 \
        || { echo "Firmware flash failed" >&2; exit 1; }
fi

# ── Monitor — capture serial output after reset ────────────────────────────
echo "==> monitor: capturing ${LINES} lines -> ${RUN_LOG}" >&2
"$PYEXE" - "$PORT" "$LINES" <<'PYEOF' | tee "$RUN_LOG"
import serial, sys, time

port  = sys.argv[1] if len(sys.argv) > 1 and sys.argv[1] else None
limit = int(sys.argv[2]) if len(sys.argv) > 2 else 200

if not port:
    import serial.tools.list_ports
    ports = list(serial.tools.list_ports.comports())
    if not ports:
        print("No serial ports found", file=sys.stderr)
        sys.exit(1)
    port = ports[0].device
    print(f"Auto-detected port: {port}", file=sys.stderr)

time.sleep(3)  # wait for USB-CDC re-enumeration and ROM boot noise to pass
s = serial.Serial(port, 115200, timeout=1)
print("Serial open, waiting for output...", file=sys.stderr)

count    = 0
deadline = time.time() + 60  # safety stop

while count < limit and time.time() < deadline:
    line = s.readline()
    if not line:
        continue
    decoded = line.decode("utf-8", errors="replace").rstrip()
    if not decoded or '\x00' in decoded:
        continue
    ratio = sum(1 for c in decoded if c.isprintable()) / len(decoded)
    if ratio < 0.7 or not decoded[0].isprintable():
        continue
    print(decoded, flush=True)
    count += 1

s.close()
PYEOF

echo "" >&2
echo "Done. Output saved to $RUN_LOG" >&2
