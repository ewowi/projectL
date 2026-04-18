#!/bin/bash
# flash-and-monitor.sh — flash firmware (and optionally LittleFS) to one ESP32 board.
#
# Usage: scripts/flash-and-monitor.sh [--board <env>] [--port <dev>] [--flash-fs] [--serial] [--lines <n>] [--help]
#
#   --board <env>    PlatformIO environment to flash (default: from secrets/ports.json _default)
#   --port  <dev>    Serial port (default: from secrets/ports.json entry for --board)
#   --flash-fs       Also flash the LittleFS filesystem image.
#                    WARNING: erases all device state (modulemanager.json, saved controls, etc.).
#                    If secrets/wifi.json exists, WiFi credentials are injected before flashing.
#   --serial         Capture serial output after flash and save to build-logs/run-<env>.log.
#                    Default: skip serial capture (use log-esp32.sh --serial for that instead).
#   --lines <n>      Serial lines to capture when --serial is given (default: 200)
#   --help           Print this message and exit
#
# Log files:
#   build-logs/build-<env>.log   flash output (firmware + optional FS)
#   build-logs/run-<env>.log     serial capture (only written when --serial is given)
#
# Examples:
#   scripts/flash-and-monitor.sh
#   scripts/flash-and-monitor.sh --board esp32s3_n16r8 --port /dev/cu.usbmodem2021401
#   scripts/flash-and-monitor.sh --board esp32s3_n16r8 --flash-fs
#   scripts/flash-and-monitor.sh --board esp32dev --serial --lines 300

set -o pipefail

PORT=""
LINES=200
BOARD=""
FLASH_FS=0
SERIAL=0

print_help() {
    sed -n '2,22p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
}

while [ $# -gt 0 ]; do
    case "$1" in
        --board)    BOARD="$2"; shift 2 ;;
        --port)     PORT="$2";  shift 2 ;;
        --lines)    LINES="$2"; shift 2 ;;
        --flash-fs) FLASH_FS=1; shift   ;;
        --serial)   SERIAL=1;   shift   ;;
        --help|-h)  print_help ;;
        /dev/*) PORT="$1"; shift ;;  # legacy positional
        [0-9]*) LINES="$1"; shift ;; # legacy positional
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

PYEXE="${HOME}/.platformio/penv/bin/python"
if ! command -v "$PYEXE" > /dev/null 2>&1; then
    echo "ERROR: PlatformIO penv Python not found at $PYEXE" >&2
    exit 1
fi

# Resolve BOARD and PORT from secrets/ports.json.
PORTS_DEFAULTS=$("$PYEXE" -c "
import sys, json, os
board = '$BOARD'; port = '$PORT'
ports = {}
if os.path.exists('secrets/ports.json'):
    try:
        ports = json.load(open('secrets/ports.json'))
    except Exception:
        pass
entries = {k: v for k, v in ports.items() if isinstance(v, dict)}
if not board and not port:
    port  = ports.get('_default', '')
    board = entries.get(port, {}).get('env', 'esp32dev') if port else 'esp32dev'
elif board and not port:
    for path, e in entries.items():
        if e.get('env') == board:
            port = path; break
elif port and not board:
    board = entries.get(port, {}).get('env', 'esp32dev')
if not board: board = 'esp32dev'
print(board); print(port)
")
BOARD=$(echo "$PORTS_DEFAULTS" | sed -n '1p')
PORT=$(echo  "$PORTS_DEFAULTS" | sed -n '2p')

BUILD_LOG="build-logs/build-${BOARD}.log"
RUN_LOG="build-logs/run-${BOARD}.log"

PIO="${HOME}/.platformio/penv/bin/pio"
if ! command -v "$PIO" > /dev/null 2>&1; then
    echo "ERROR: PlatformIO not found at $PIO" >&2
    exit 1
fi

ESPTOOL="${HOME}/.platformio/packages/tool-esptoolpy/esptool.py"
BOOT_APP0="${HOME}/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"
mkdir -p build-logs

# ── WiFi credential injection (optional, only when --flash-fs given) ───────
WIFI_SECRET="secrets/wifi.json"
INJECT_WIFI=0
if [ "$FLASH_FS" = "1" ] && [ -f "$WIFI_SECRET" ]; then
    INJECT_WIFI=1
    echo "==> injecting WiFi credentials from $WIFI_SECRET" >&2
    mkdir -p data/state
    "$PYEXE" -c "
import json
with open('$WIFI_SECRET') as f:
    c = json.load(f)
ssid = c.get('ssid', ''); password = c.get('password', '')
with open('data/state/sta1.json', 'w') as f:
    json.dump({'ssid': ssid, 'password': password}, f)
print(f'  ssid: {ssid or \"(empty)\"}', flush=True)
"
    echo "==> build LittleFS image [$BOARD]" >&2
    "$PIO" run --environment "$BOARD" --target buildfs \
        2>&1 >&2 \
        || { echo "LittleFS build failed" >&2; exit 1; }
fi

# ── Flash ──────────────────────────────────────────────────────────────────
if [ "$INJECT_WIFI" = "1" ] && [ -f "$ESPTOOL" ] && [ -f "$BOOT_APP0" ]; then
    CHIP=$("$PYEXE" -c "
import sys, json, os, configparser
board_env = '$BOARD'
cfg = configparser.ConfigParser(); cfg.read('platformio.ini')
section = f'env:{board_env}'
board_id = cfg.get(section, 'board', fallback='') if cfg.has_section(section) else ''
if board_id:
    board_json = os.path.expanduser(f'~/.platformio/boards/{board_id}.json')
    if os.path.exists(board_json):
        mcu = json.load(open(board_json)).get('build', {}).get('mcu', '')
        if mcu: print(mcu); exit(0)
name = board_env.lower()
for chip in ('esp32s3','esp32s2','esp32c3','esp32c6','esp32p4','esp32h2'):
    if chip in name: print(chip); exit(0)
print('esp32')
")
    echo "==> detected chip: $CHIP" >&2

    FS_BIN=".pio/build/${BOARD}/littlefs.bin"
    FW_BIN=".pio/build/${BOARD}/firmware.bin"
    BL_BIN=".pio/build/${BOARD}/bootloader.bin"
    PT_BIN=".pio/build/${BOARD}/partitions.bin"

    FS_OFFSET=$("$PYEXE" -c "
import csv, os
board = '$BOARD'
csv_path = f'partitions/{board}.csv'
if not os.path.exists(csv_path): print('0x810000'); exit(0)
with open(csv_path) as f:
    for row in csv.reader(r for r in f if not r.startswith('#')):
        row = [c.strip() for c in row]
        if len(row) >= 5 and row[2] in ('spiffs','littlefs','fat'): print(row[3]); exit(0)
        if len(row) >= 5 and row[1]=='data' and row[2] not in ('nvs','ota','coredump'): print(row[3]); exit(0)
print('0x810000')
")
    case "$CHIP" in
        esp32|esp32s2)   BL_OFFSET="0x1000"  ;;
        esp32p4|esp32c5) BL_OFFSET="0x2000"  ;;
        *)               BL_OFFSET="0x0000"  ;;
    esac

    echo "==> flash LittleFS + firmware [$BOARD${PORT:+ on $PORT}]" >&2
    "$PYEXE" "$ESPTOOL" \
        --chip "$CHIP" ${PORT:+--port "$PORT"} \
        --baud 460800 --before default-reset --after hard-reset --no-stub \
        write-flash --flash-mode keep --flash-freq keep --flash-size detect \
        "$FS_OFFSET" "$FS_BIN" "$BL_OFFSET" "$BL_BIN" \
        0x8000 "$PT_BIN" 0xe000 "$BOOT_APP0" 0x10000 "$FW_BIN" \
        2>&1 | grep -v "Writing at" >&2 \
        || { echo "Flash failed" >&2; exit 1; }
else
    echo "==> flash firmware [$BOARD${PORT:+ on $PORT}]" >&2
    "$PIO" run --environment "$BOARD" --target upload ${PORT:+--upload-port "$PORT"} \
        2>&1 >&2 \
        || { echo "Firmware flash failed" >&2; exit 1; }
fi

# ── Serial capture (opt-in via --serial) ───────────────────────────────────
if [ "$SERIAL" = "1" ]; then
    echo "==> serial capture: ${LINES} lines -> ${RUN_LOG}" >&2
    sh scripts/log-esp32.sh --serial \
        ${BOARD:+--board "$BOARD"} \
        ${PORT:+--port  "$PORT"}  \
        --lines "$LINES"
else
    echo "==> flash complete. Run 'scripts/log-esp32.sh' to collect runtime info via REST." >&2
fi
