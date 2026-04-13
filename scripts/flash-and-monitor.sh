#!/bin/sh
# Flash firmware to a connected ESP32 and capture serial output to a log.
# Usage: scripts/flash-and-monitor.sh [port] [lines]
#   port   Serial port, e.g. /dev/cu.usbserial-20210 (default: auto-detect)
#   lines  Number of clean output lines to capture (default: 200)
#
# The ESP32 is reset via RTS when the serial port opens, so capture starts
# from boot. ROM bootloader lines (garbled at 115200 baud) are filtered out.
# Flash output goes to stderr (terminal only). Serial output goes to
# build-logs/run-esp32.log and to the terminal.
#
# Requires: pio (PlatformIO CLI), python3 with pyserial
#
# Examples:
#   scripts/flash-and-monitor.sh
#   scripts/flash-and-monitor.sh /dev/cu.usbserial-20210
#   scripts/flash-and-monitor.sh /dev/cu.usbserial-20210 300

PORT=${1:-}
LINES=${2:-200}
LOG=build-logs/run-esp32.log

# Flash — redirect to stderr so log stays clean
if [ -n "$PORT" ]; then
    echo "Flashing firmware to $PORT..." >&2
    pio run --target upload --upload-port "$PORT" >&2 || { echo "Flash failed" >&2; exit 1; }
else
    echo "Flashing firmware (auto-detect port)..." >&2
    pio run --target upload >&2 || { echo "Flash failed" >&2; exit 1; }
fi

# Monitor via pyserial — output goes to both terminal and log
echo "Capturing ${LINES} lines from boot${PORT:+ on $PORT} -> ${LOG}" >&2
python3 - "$PORT" "$LINES" <<'PYEOF' | tee "$LOG"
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

# Reset the ESP32 by toggling RTS (connected to EN on most dev boards).
# This gives us a clean boot capture without re-flashing.
s.setRTS(True)
time.sleep(0.1)
s.setRTS(False)
print("ESP32 reset, capturing from boot...", file=sys.stderr)

count = 0
deadline = time.time() + 60  # safety: stop after 60s regardless

while count < limit and time.time() < deadline:
    line = s.readline()
    if not line:
        continue
    decoded = line.decode("utf-8", errors="replace").rstrip()
    if not decoded:
        continue
    # Skip ROM bootloader lines and partial lines caught mid-transmission.
    # Two checks:
    #   1. Overall printable ratio < 0.7 → ROM garbage at 74880 baud.
    #   2. First character not printable → we connected mid-line (partial line).
    printable_ratio = sum(1 for c in decoded if c.isprintable()) / len(decoded)
    if printable_ratio < 0.7 or not decoded[0].isprintable():
        continue
    print(decoded, flush=True)
    count += 1

s.close()
PYEOF

echo "" >&2
echo "Done. Output saved to $LOG" >&2
