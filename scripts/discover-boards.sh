#!/bin/sh
# discover-boards.sh — scan USB serial ports and update secrets/ports.json.
#
# Usage: scripts/discover-boards.sh [--timeout <s>] [--reset] [--set-default] [--help]
#
#   --timeout <s>   Seconds to listen on each port (default: 15).
#                   Must cover at least one HEALTH cycle (printed every 10 s).
#   --reset         Toggle DTR to soft-reset each device before listening.
#                   Needed to capture "projectMM hello [env]" when a device
#                   is already mid-run.  Skip if you don't want to disrupt
#                   running devices.
#   --set-default   Update the _default key in ports.json to the first
#                   confirmed projectMM board found this run.
#   --help          Print this message and exit.
#
# What it does:
#   1. Enumerates all USB serial ports via OS glob (/dev/cu.usb*, /dev/cu.usbmodem*
#      on macOS; /dev/ttyUSB*, /dev/ttyACM* on Linux).  Every port is recorded.
#   2. Ports with known non-ESP32 VIDs are added to inventory without scanning.
#   3. ESP32-like ports are opened at 115200; optionally DTR-reset; read for
#      --timeout seconds.  Parses projectMM output:
#        projectMM hello [<env>]          → env, firmware=projectmm
#        HEALTH module=Network device=<name> mac=<mac>
#        HEALTH module=WifiSta sta=connected ssid=<ssid> ip=<ip>
#   4. Merges all results into secrets/ports.json (port path as key).
#      The "test" field is never overwritten — set it manually to mark boards
#      that should be included in automated flash/test scripts.
#   5. With --set-default: updates the _default key to the first confirmed
#      projectMM board found this run.
#
# Port identification:
#   Primary:  "projectMM hello [<env>]" line captured during the listen window.
#   Fallback: existing ports.json entry with matching MAC (avoids env=unknown
#             when the device is mid-run and --reset is not used).
#
# Prerequisite: PlatformIO penv Python at ~/.platformio/penv/bin/python
#   (provides pyserial — no separate install needed)
#
# Examples:
#   scripts/discover-boards.sh
#   scripts/discover-boards.sh --reset --timeout 20 --set-default

TIMEOUT=15
RESET=0
SET_DEFAULT=0

print_help() {
    sed -n '2,43p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
}

while [ $# -gt 0 ]; do
    case "$1" in
        --timeout)      TIMEOUT="$2";  shift 2 ;;
        --reset)        RESET=1;        shift   ;;
        --set-default)  SET_DEFAULT=1;  shift   ;;
        --update-ports) SET_DEFAULT=1;  shift   ;; # legacy alias
        --help|-h)      print_help ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

PYEXE="${HOME}/.platformio/penv/bin/python"
if ! command -v "$PYEXE" > /dev/null 2>&1; then
    echo "ERROR: PlatformIO penv Python not found at: ${PYEXE}" >&2
    echo "  Reinstall PlatformIO to restore the penv." >&2
    exit 1
fi

"$PYEXE" - "$TIMEOUT" "$RESET" "$SET_DEFAULT" <<'PYEOF'
import sys, json, os, re, time, datetime, glob, platform

timeout      = int(sys.argv[1])
do_reset     = sys.argv[2] == "1"
set_default  = sys.argv[3] == "1"

PORTS_FILE = "secrets/ports.json"

# ── Known ESP32 USB VID/PID combinations ─────────────────────────────────────
ESP32_VIDS = {
    0x303A,  # Espressif USB-CDC (ESP32-S3, C3, C6 …)
    0x10C4,  # Silicon Labs CP210x
    0x1A86,  # QinHeng CH340 / CH341
    0x0403,  # FTDI
}

def is_esp32_port(p):
    if hasattr(p, 'vid') and p.vid in ESP32_VIDS:
        return True
    desc = (p.description or "").lower()
    return any(k in desc for k in ("serial", "usb", "uart", "jtag", "cp210", "ch340", "ftdi"))

def read_port(device, secs, reset):
    import serial
    try:
        s = serial.Serial(device, 115200, timeout=1)
    except Exception as e:
        print(f"  skip: {e}", file=sys.stderr)
        return []
    if reset:
        s.dtr = False; time.sleep(0.1); s.dtr = True; time.sleep(0.3)
        s.reset_input_buffer()
    lines = []
    deadline = time.time() + secs
    print(f"  listening {secs}s …", file=sys.stderr)
    while time.time() < deadline:
        try:
            raw = s.readline()
        except Exception:
            break
        if not raw: continue
        try:
            line = raw.decode("utf-8", errors="replace").rstrip()
        except Exception:
            continue
        if not line: continue
        if sum(1 for c in line if c.isprintable()) / max(len(line), 1) >= 0.7:
            lines.append(line)
    try: s.close()
    except Exception: pass
    return lines

def parse_device_info(lines):
    info = {}
    for line in lines:
        m = re.search(r'projectMM hello \[([^\]]+)\]', line)
        if m: info['env'] = m.group(1)
        m = re.search(r'HEALTH module=Network device=(\S+) mac=(\S+)', line)
        if m: info['device_name'] = m.group(1); info['mac'] = m.group(2)
        m = re.search(r'HEALTH module=WifiSta sta=connected ssid=(\S+) ip=(\S+)', line)
        if m: info['ssid'] = m.group(1); info['ip'] = m.group(2)
    return info

# ── Load existing ports.json ──────────────────────────────────────────────────
ports = {}
if os.path.exists(PORTS_FILE):
    try:
        with open(PORTS_FILE) as f:
            ports = json.load(f)
    except Exception:
        pass

# MAC→port reverse map for mid-run identity without --reset.
mac_to_port = {
    v.get('mac'): k
    for k, v in ports.items()
    if isinstance(v, dict) and v.get('mac')
}

# ── Enumerate all USB serial ports via OS glob ────────────────────────────────
def glob_serial_ports():
    system = platform.system()
    if system == "Darwin":
        return sorted(set(glob.glob("/dev/cu.usb*") + glob.glob("/dev/cu.usbmodem*")))
    elif system == "Linux":
        return sorted(set(glob.glob("/dev/ttyUSB*") + glob.glob("/dev/ttyACM*")))
    return []

glob_paths = glob_serial_ports()

try:
    import serial.tools.list_ports
    pyserial_map = {p.device: p for p in serial.tools.list_ports.comports()}
except Exception:
    pyserial_map = {}

all_paths = glob_paths  # glob is authoritative; pyserial only enriches

if not all_paths:
    print("No serial ports found.")
    sys.exit(0)

print(f"Found {len(all_paths)} serial port(s) ({len(glob_paths)} via glob, "
      f"{len(pyserial_map)} via pyserial).")
if not do_reset:
    print("Tip: run with --reset to reboot devices and capture the 'hello [env]' line.")

scan_paths      = []
inventory_paths = []
for path in all_paths:
    p = pyserial_map.get(path)
    if p is None or is_esp32_port(p):
        scan_paths.append(path)
    else:
        inventory_paths.append(path)

if inventory_paths:
    print("Inventory-only (not scanned):")
    for path in inventory_paths:
        p = pyserial_map.get(path)
        vid = f"VID=0x{p.vid:04X}" if p and p.vid else "no VID"
        print(f"  {path}  ({p.description if p else 'unknown'})  [{vid}]")

# ── Scan ESP32-like ports ─────────────────────────────────────────────────────
scanned = []

for path in scan_paths:
    p    = pyserial_map.get(path)
    desc = p.description if p else ""
    print(f"\nPort: {path}  ({desc})", file=sys.stderr)
    lines = read_port(path, timeout, do_reset)
    info  = parse_device_info(lines)
    info['port']        = path
    info['description'] = desc

    # Infer env from MAC when device is mid-run (no hello line captured).
    if 'env' not in info and 'mac' in info and info['mac'] in mac_to_port:
        existing = ports.get(mac_to_port[info['mac']], {})
        if existing.get('env'):
            info['env'] = existing['env']
            print(f"  env inferred from MAC: {info['env']}", file=sys.stderr)

    scanned.append(info)
    print(f"  env={info.get('env','?')}  ip={info.get('ip','-')}  "
          f"mac={info.get('mac','-')}  device={info.get('device_name','-')}")

# ── Merge into ports.json ─────────────────────────────────────────────────────
now = datetime.datetime.now().strftime("%Y-%m-%dT%H:%M:%S")

def merge_port(path, info, desc=""):
    entry = ports.setdefault(path, {})
    entry['last_seen'] = now
    if desc or info.get('description'):
        entry['description'] = desc or info.get('description', '')
    for field in ('env', 'mac', 'device_name', 'ip', 'ssid'):
        if field in info:
            entry[field] = info[field]
    if info.get('env'):
        entry['firmware'] = 'projectmm'
    elif entry.get('mac') or entry.get('device_name'):
        entry['firmware'] = 'projectmm'   # identity from a previous run
    else:
        entry.setdefault('firmware', 'unknown')
    # Never overwrite 'test' — user sets this manually.

for info in scanned:
    merge_port(info['port'], info)

for path in inventory_paths:
    p = pyserial_map.get(path)
    merge_port(path, {}, desc=p.description if p else "")

os.makedirs("secrets", exist_ok=True)
with open(PORTS_FILE, 'w') as f:
    json.dump(ports, f, indent=2)
print(f"\nWrote {PORTS_FILE}")

# ── Optionally set _default ───────────────────────────────────────────────────
if not set_default:
    print("Run with --set-default to update the _default key in ports.json.")
    sys.exit(0)

for info in scanned:
    if info.get('env'):
        ports['_default'] = info['port']
        with open(PORTS_FILE, 'w') as f:
            json.dump(ports, f, indent=2)
        print(f"_default set to {info['port']} ({info['env']})")
        break
PYEOF
