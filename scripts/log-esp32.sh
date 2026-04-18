#!/bin/sh
# log-esp32.sh — collect runtime info from ESP32 boards and save to build-logs/run-<env>.log.
#
# Default: fetches GET /api/system from each board's WiFi IP (from secrets/ports.json).
#          The response is pretty-printed JSON with a timestamp header.
#
# With --serial: captures serial output instead (useful when WiFi is not yet connected).
#
# Usage: scripts/log-esp32.sh [--board <env>] [--serial] [--lines <n>] [--port <dev>] [--help]
#
#   --board <env>    Log only this environment (default: all test:true boards with IPs)
#   --serial         Capture serial output instead of REST API call
#   --lines <n>      Lines to capture in serial mode (default: 200)
#   --port  <dev>    Serial port — only used with --serial
#   --help           Print this message and exit

set -e

BOARD=""
SERIAL=0
LINES=200
PORT=""
PYEXE="${HOME}/.platformio/penv/bin/python"

print_help() {
    sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
}

while [ $# -gt 0 ]; do
    case "$1" in
        --board)   BOARD="$2"; shift 2 ;;
        --serial)  SERIAL=1;   shift   ;;
        --lines)   LINES="$2"; shift 2 ;;
        --port)    PORT="$2";  shift 2 ;;
        --help|-h) print_help ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

if ! command -v "$PYEXE" > /dev/null 2>&1; then
    echo "ERROR: PlatformIO penv Python not found at $PYEXE" >&2
    exit 1
fi

# Resolve boards: "env:ip:port" lines from ports.json.
BOARDS_INFO=$("$PYEXE" -c "
import json, sys, os
board = '$BOARD'
forced_port = '$PORT'
try:
    ports = json.load(open('secrets/ports.json'))
except Exception:
    ports = {}
entries = {k: v for k, v in ports.items() if isinstance(v, dict)}
if board:
    for path, e in entries.items():
        if e.get('env') == board:
            print(f\"{board}:{e.get('ip','')}:{forced_port or path}\")
            sys.exit(0)
    print(f\"{board}::{forced_port}\")
else:
    for path, e in entries.items():
        if e.get('test') and e.get('env'):
            print(f\"{e['env']}:{e.get('ip','')}:{forced_port or path}\")
")

if [ -z "$BOARDS_INFO" ]; then
    echo "==> no boards to log" >&2
    exit 0
fi

mkdir -p build-logs
PASS=0; FAIL=0

while IFS=: read ENV IP PORT_ENTRY; do
    [ -z "$ENV" ] && continue
    RUN_LOG="build-logs/run-${ENV}.log"

    if [ "$SERIAL" = "1" ]; then
        # Serial capture mode.
        USE_PORT="${PORT:-$PORT_ENTRY}"
        echo "==> serial log [$ENV${USE_PORT:+ on $USE_PORT}] -> $RUN_LOG" >&2
        if "$PYEXE" - "$USE_PORT" "$LINES" > "$RUN_LOG" 2>/dev/null <<'PYEOF'; then
import serial, sys, time
port  = sys.argv[1] if len(sys.argv) > 1 and sys.argv[1] else None
limit = int(sys.argv[2]) if len(sys.argv) > 2 else 200
if not port:
    import serial.tools.list_ports
    pts = list(serial.tools.list_ports.comports())
    port = pts[0].device if pts else None
if not port:
    print("No serial port found", file=sys.stderr); sys.exit(1)
time.sleep(2)
s = serial.Serial(port, 115200, timeout=1)
count = 0; deadline = time.time() + 60
while count < limit and time.time() < deadline:
    line = s.readline()
    if not line: continue
    decoded = line.decode("utf-8", errors="replace").rstrip()
    if not decoded or '\x00' in decoded: continue
    ratio = sum(1 for c in decoded if c.isprintable()) / len(decoded)
    if ratio < 0.7 or not decoded[0].isprintable(): continue
    print(decoded, flush=True)
    count += 1
s.close()
PYEOF
            echo "    PASS: serial log [$ENV]" >&2
            PASS=$((PASS+1))
        else
            echo "    FAIL: serial log [$ENV]" >&2
            FAIL=$((FAIL+1))
        fi

    else
        # REST mode — requires WiFi IP from ports.json.
        if [ -z "$IP" ]; then
            echo "==> skip [$ENV]: no IP in secrets/ports.json (run with --serial for serial capture)" >&2
            continue
        fi
        URL="http://${IP}/api/system"
        echo "==> REST log [$ENV] $URL -> $RUN_LOG" >&2
        RESPONSE=$(curl -sf --max-time 5 "$URL" 2>/dev/null) || RESPONSE=""
        if [ -n "$RESPONSE" ]; then
            {
                echo "# $ENV — $(date)"
                echo "$RESPONSE" | "$PYEXE" -m json.tool 2>/dev/null || echo "$RESPONSE"
            } > "$RUN_LOG"
            echo "    PASS: REST log [$ENV]" >&2
            PASS=$((PASS+1))
        else
            echo "    FAIL: could not reach $URL" >&2
            FAIL=$((FAIL+1))
        fi
    fi
done <<EOF
$BOARDS_INFO
EOF

echo "" >&2
echo "=== log-esp32.sh: $PASS logged, $FAIL failed ===" >&2
[ "$FAIL" = "0" ] || [ "$PASS" -gt "0" ]
