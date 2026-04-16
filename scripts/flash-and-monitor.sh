#!/bin/sh
# Flash firmware to a connected ESP32 and capture serial output to a log.
# Usage: scripts/flash-and-monitor.sh [port] [lines]
#   port   Serial port, e.g. /dev/cu.cu.usbserial-20213431, (default: auto-detect)
#   lines  Number of clean output lines to capture (default: 200)
#
# The firmware inserts a 1.5 s delay at the start of setup() so the serial
# monitor (started here right after esptool releases the port) has time to
# connect before any application output is printed.
# ROM bootloader lines (garbled at 74880 baud) are filtered by printable-ratio.
#
# Requires: pio (PlatformIO CLI), python3 with pyserial
#
# Examples:
#   scripts/flash-and-monitor.sh
#   scripts/flash-and-monitor.sh /dev/cu.cu.usbserial-20213431,
#   scripts/flash-and-monitor.sh /dev/cu.cu.usbserial-20213431, 300

PORT=${1:-/dev/cu.cu.usbserial-20213431,}
LINES=${2:-200}
LOG=build-logs/run-esp32.log

# Prefer the PlatformIO self-managed venv (Python 3.11) over any system pio which
# may use an incompatible Python version (PlatformIO requires 3.10–3.13).
PIO="${HOME}/.platformio/penv/bin/pio"
if ! command -v "$PIO" > /dev/null 2>&1; then
    PIO=pio
fi

# Build + flash — redirect to build-esp32.log.
echo "Building and flashing to $PORT (using $PIO)..." >&2
"$PIO" run 2>&1 | tee build-logs/build-esp32.log >&2
"$PIO" run --target upload --upload-port "$PORT" 2>&1 | tee -a build-logs/build-esp32.log >&2 \
    || { echo "Flash failed" >&2; exit 1; }

# Monitor — start immediately after esptool releases the port.
# The 1.5 s firmware delay ensures setup() output is not printed until we are
# already reading. ROM bootloader lines are filtered by printable-ratio check.
# Use the pipx PlatformIO venv Python (pyserial is installed there); fall back to
# any python3 that has pyserial (system Python 3.14 may not have it).
PYEXE="${HOME}/.platformio/penv/bin/python"
if ! command -v "$PYEXE" > /dev/null 2>&1; then
    PYEXE=python3
fi
echo "Capturing ${LINES} lines from boot on $PORT -> ${LOG}" >&2
"$PYEXE" - "$PORT" "$LINES" <<'PYEOF' | tee "$LOG"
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

s = serial.Serial(port, 115200, timeout=1)
print("Serial open, waiting for output...", file=sys.stderr)

count = 0
deadline = time.time() + 60  # safety stop after 60 s

while count < limit and time.time() < deadline:
    line = s.readline()
    if not line:
        continue
    decoded = line.decode("utf-8", errors="replace").rstrip()
    if not decoded:
        continue
    printable_ratio = sum(1 for c in decoded if c.isprintable()) / len(decoded)
    if printable_ratio < 0.7 or not decoded[0].isprintable():
        continue
    print(decoded, flush=True)
    count += 1

s.close()
PYEOF

echo "" >&2
echo "Done. Output saved to $LOG" >&2
