#!/bin/sh
# test-esp32.sh — build, optionally flash, and optionally log ESP32 boards.
#
# Usage: scripts/test-esp32.sh [--board <env>] [--flash] [--flash-fs] [--log] [--serial] [--port <dev>] [--help]
#
#   --board <env>    Target a single PlatformIO environment (default: all test:true boards)
#   --flash          Flash firmware after building (firmware only; preserves device state)
#   --flash-fs       Also flash LittleFS filesystem — WARNING: erases all device state
#                    (modulemanager.json, saved controls, etc.). Requires --flash.
#   --log            Fetch runtime info after flash via GET /api/system (REST, default)
#   --serial         Used with --log: capture serial output instead of REST API call
#   --port  <dev>    Serial port (default: from secrets/ports.json, then auto-detect)
#   --help           Print this message and exit
#
# Workflow:
#   build-esp32.sh          — compile, log to build-logs/build-<env>.log
#   flash-and-monitor.sh    — upload firmware (and optionally FS) to the board
#   log-esp32.sh            — fetch runtime info via REST (or serial with --serial)
#
# Examples:
#   scripts/test-esp32.sh                              # build only, all boards
#   scripts/test-esp32.sh --board esp32s3_n16r8        # build only, one board
#   scripts/test-esp32.sh --flash                      # build + flash
#   scripts/test-esp32.sh --flash --log                # build + flash + REST log
#   scripts/test-esp32.sh --flash --log --serial       # build + flash + serial log
#   scripts/test-esp32.sh --flash --flash-fs           # build + flash firmware + FS

set -e

BOARD=""
FLASH=0
FLASH_FS=""
LOG=0
SERIAL=""
PORT=""

print_help() {
    sed -n '2,23p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
}

while [ $# -gt 0 ]; do
    case "$1" in
        --board)    BOARD="$2"; shift 2 ;;
        --flash)    FLASH=1;    shift   ;;
        --flash-fs) FLASH_FS="--flash-fs"; shift ;;
        --log)      LOG=1;      shift   ;;
        --serial)   SERIAL="--serial"; shift ;;
        --port)     PORT="$2";  shift 2 ;;
        --help|-h)  print_help ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

PASS=0; FAIL=0

run_step() {
    DESC="$1"; shift
    echo "==> $DESC" >&2
    if "$@"; then
        echo "    PASS: $DESC" >&2; PASS=$((PASS+1))
    else
        echo "    FAIL: $DESC" >&2; FAIL=$((FAIL+1))
    fi
}

# Step 1: Build.
run_step "build${BOARD:+ [$BOARD]}" \
    sh scripts/build-esp32.sh ${BOARD:+--board "$BOARD"}

# Step 2: Flash (optional).
if [ "$FLASH" = "1" ]; then
    run_step "flash${BOARD:+ [$BOARD]}${PORT:+ on $PORT}" \
        sh scripts/flash-and-monitor.sh \
            ${BOARD:+--board "$BOARD"} \
            ${PORT:+--port  "$PORT"}  \
            $FLASH_FS
fi

# Step 3: Log runtime info (optional).
if [ "$LOG" = "1" ]; then
    run_step "log${BOARD:+ [$BOARD]}" \
        sh scripts/log-esp32.sh \
            ${BOARD:+--board  "$BOARD"} \
            ${PORT:+--port    "$PORT"}  \
            $SERIAL
fi

echo "" >&2
echo "=== test-esp32.sh: $PASS passed, $FAIL failed ===" >&2
[ "$FAIL" = "0" ]
