#!/bin/sh
# test-esp32.sh — compile all ESP32 environments, then optionally flash + monitor one board.
#
# Usage: scripts/test-esp32.sh [--board <env>] [--flash] [--flash-fs] [--port <dev>] [--help]
#
#   --board <env>    PlatformIO env to flash (default: esp32s3_n16r8)
#                    All envs are always compiled; only --board is flashed.
#   --flash          Flash + monitor the selected board after compile
#   --flash-fs       Also flash the LittleFS filesystem image (WARNING: erases all
#                    device state: modulemanager.json, saved controls, etc.)
#                    Requires --flash. Omit to preserve existing device state.
#   --port  <dev>    Serial port (default: read from secrets/ports.json, then auto-detect)
#   --help           Print this message and exit
#
# Prerequisite: PlatformIO self-managed penv at ~/.platformio/penv/bin/pio
#   Install: curl -fsSL https://raw.githubusercontent.com/platformio/platformio-core-installer/master/get-platformio.py | python3
#   Or:      pipx install platformio
#
#   Do NOT use a system-level pio — it may use an incompatible Python version.
#   If the penv pio is missing, install/reinstall PlatformIO; do not fall back.
#
# Port resolution order (first match wins):
#   1. --port <dev> flag
#   2. secrets/ports.json  e.g. {"esp32s3_n16r8": "/dev/cu.usbmodem2021401",
#                                 "esp32dev":      "/dev/cu.usbserial-20213431"}
#   3. PlatformIO / pyserial auto-detect (works when only one board is connected)
#
# WiFi credential injection:
#   Create secrets/wifi.json (gitignored) with {"ssid":"...","password":"..."}.
#   When --flash --flash-fs is given and this file exists, credentials are injected
#   into the LittleFS image and flashed alongside the firmware.
#   See secrets/wifi.json.template for the format.
#
# Log files (per board):
#   build-logs/build-<env>.log      compile output per env
#   build-logs/run-<board>.log      serial monitor output
#
# Examples:
#   scripts/test-esp32.sh
#   scripts/test-esp32.sh --flash
#   scripts/test-esp32.sh --board esp32dev --flash
#   scripts/test-esp32.sh --board esp32dev --flash --flash-fs
#   scripts/test-esp32.sh --board esp32dev --flash --port /dev/cu.usbserial-20213431

set -e

BOARD=""
FLASH=0
FLASH_FS=""
PORT=""

print_help() {
    sed -n '2,29p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
}

while [ $# -gt 0 ]; do
    case "$1" in
        --board)    BOARD="$2"; shift 2 ;;
        --flash)    FLASH=1;    shift   ;;
        --flash-fs) FLASH_FS="--flash-fs"; shift   ;;
        --port)     PORT="$2";  shift 2 ;;
        --help|-h)  print_help ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

# ── Board + port resolution (secrets/ports.json → fallback) ───────────────
PORTS_FILE="secrets/ports.json"
PYEXE="${HOME}/.platformio/penv/bin/python"

# Read test boards and resolve BOARD/PORT from the new port-keyed format.
# TEST_BOARDS is a newline-separated list of "env:port" pairs for test:true entries.
if [ -f "$PORTS_FILE" ]; then
    TEST_BOARDS=$("$PYEXE" - "$BOARD" "$PORT" <<'PYEOF'
import sys, json, os
board = sys.argv[1]
port  = sys.argv[2]
ports = json.load(open("secrets/ports.json"))
entries = {k: v for k, v in ports.items() if isinstance(v, dict)}

if board or port:
    # Explicit --board/--port: resolve just that one entry.
    if board and not port:
        port = next((k for k, v in entries.items() if v.get("env") == board), "")
    elif port and not board:
        board = entries.get(port, {}).get("env", "")
    if board:
        print(f"{board}:{port}")
else:
    # No explicit args: use all test:true entries.
    for path, e in entries.items():
        if e.get("test") and e.get("env"):
            print(f"{e['env']}:{path}")
PYEOF
    )
fi

if [ -z "$TEST_BOARDS" ]; then
    BOARD=${BOARD:-esp32s3_n16r8}
    TEST_BOARDS="${BOARD}:${PORT}"
    echo "==> no test:true boards in $PORTS_FILE — falling back to $BOARD" >&2
fi

echo "==> test boards:" >&2
echo "$TEST_BOARDS" | while IFS=: read env port; do
    echo "    $env  ${port:-auto-detect}" >&2
done

# ── Prerequisite check ─────────────────────────────────────────────────────
PIO="${HOME}/.platformio/penv/bin/pio"
if ! command -v "$PIO" > /dev/null 2>&1; then
    echo "ERROR: PlatformIO penv not found at: ${PIO}" >&2
    echo "" >&2
    echo "Install PlatformIO (provides its own isolated Python 3.11 env):" >&2
    echo "  curl -fsSL https://raw.githubusercontent.com/platformio/platformio-core-installer/master/get-platformio.py | python3" >&2
    echo "  or: pipx install platformio" >&2
    echo "" >&2
    echo "Do NOT use a system pio — it may use an incompatible Python version." >&2
    exit 1
fi

mkdir -p build-logs

PASS=0
FAIL=0

run_step() {
    DESC="$1"; shift; LOG="$1"; shift
    echo "==> $DESC" >&2
    if "$@" 2>&1 | tee -a "$LOG" >&2; then
        echo "    PASS: $DESC" >&2; PASS=$((PASS+1))
    else
        echo "    FAIL: $DESC" >&2; FAIL=$((FAIL+1))
    fi
}

# ── Compile + optionally flash all test boards ────────────────────────────
while IFS=: read ENV PORT_ENTRY; do
    [ -z "$ENV" ] && continue
    # Truncate build log before compile so each run starts fresh.
    : > "build-logs/build-${ENV}.log"
    run_step "compile [$ENV]" \
        "build-logs/build-${ENV}.log" \
        "$PIO" run --environment "$ENV"

    if [ "$FLASH" = "1" ]; then
        PORT_LABEL="${PORT_ENTRY:-auto-detect}"
        # flash-and-monitor.sh manages its own build and run logs; route
        # any leftover stdout/stderr here to the build log (append).
        run_step "flash + monitor [$ENV on $PORT_LABEL]" \
            "build-logs/build-${ENV}.log" \
            sh scripts/flash-and-monitor.sh --board "$ENV" \
                ${PORT_ENTRY:+--port "$PORT_ENTRY"} \
                $FLASH_FS
    fi
done <<EOF
$TEST_BOARDS
EOF

# ── Summary ───────────────────────────────────────────────────────────────
echo "" >&2
echo "=== test-esp32.sh: $PASS passed, $FAIL failed ===" >&2
[ "$FAIL" = "0" ]
