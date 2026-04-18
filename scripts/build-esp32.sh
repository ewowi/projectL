#!/bin/sh
# build-esp32.sh — compile ESP32 firmware for all test:true boards (or one specified board).
#
# Usage: scripts/build-esp32.sh [--board <env>] [--help]
#
#   --board <env>    Build only this PlatformIO environment (default: all test:true boards)
#   --help           Print this message and exit
#
# Logs: build-logs/build-<env>.log per board.
# Uses PlatformIO's own isolated Python env — no system Python conflicts.

set -e

BOARD=""
PYEXE="${HOME}/.platformio/penv/bin/python"
PIO="${HOME}/.platformio/penv/bin/pio"

print_help() {
    sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
}

while [ $# -gt 0 ]; do
    case "$1" in
        --board)   BOARD="$2"; shift 2 ;;
        --help|-h) print_help ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

if ! command -v "$PIO" > /dev/null 2>&1; then
    echo "ERROR: PlatformIO not found at $PIO" >&2
    echo "  Install: curl -fsSL https://raw.githubusercontent.com/platformio/platformio-core-installer/master/get-platformio.py | python3" >&2
    exit 1
fi

# Resolve list of environments to build.
if [ -n "$BOARD" ]; then
    ENVS="$BOARD"
elif [ -f "secrets/ports.json" ] && command -v "$PYEXE" > /dev/null 2>&1; then
    ENVS=$("$PYEXE" -c "
import json, sys
try:
    ports = json.load(open('secrets/ports.json'))
    envs = [v.get('env') for v in ports.values() if isinstance(v, dict) and v.get('test') and v.get('env')]
    print('\n'.join(envs))
except Exception as e:
    print('esp32s3_n16r8', file=sys.stderr)
")
else
    ENVS="esp32s3_n16r8"
fi

if [ -z "$ENVS" ]; then
    ENVS="esp32s3_n16r8"
    echo "==> no test:true boards in secrets/ports.json — defaulting to $ENVS" >&2
fi

mkdir -p build-logs
PASS=0; FAIL=0

for ENV in $ENVS; do
    LOG="build-logs/build-${ENV}.log"
    echo "==> build [$ENV] -> $LOG" >&2
    : > "$LOG"
    if "$PIO" run --environment "$ENV" 2>&1 | tee "$LOG" >&2; then
        echo "    PASS: build [$ENV]" >&2
        PASS=$((PASS+1))
    else
        echo "    FAIL: build [$ENV]" >&2
        FAIL=$((FAIL+1))
    fi
done

echo "" >&2
echo "=== build-esp32.sh: $PASS passed, $FAIL failed ===" >&2
[ "$FAIL" = "0" ]
