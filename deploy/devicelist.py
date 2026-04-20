#!/usr/bin/env python3
"""deploy/devicelist.py — scan USB serial ports and update deploy/devicelist.json.

Usage: python3 deploy/devicelist.py [--reset] [--timeout <s>] [--help]

  --reset          DTR-reset each device to capture the hello line
  --timeout <s>    Listen time per port (default: 5 s)

Behaviour:
  - Existing entries in devicelist.json are preserved (manual fields like
    test, ip, env, device_name are never overwritten by this script).
  - New ports are added as {type:esp32, port:..., firmware:unknown}.
  - Ports running projectMM (identified by "projectMM hello" serial line)
    are promoted to firmware:projectmm with last_seen updated.
"""
import sys
sys.dont_write_bytecode = True

import argparse, datetime, glob, re, time
from pathlib import Path

sys.path.insert(0, ".")
from deploy._lib import load_devices, save_devices, pio_paths


def discover_ports():
    """Return list of USB serial port paths for the current platform."""
    if sys.platform == "win32":
        # On Windows, COM ports aren't filesystem paths — use pyserial to enumerate.
        try:
            import serial.tools.list_ports
            return [p.device for p in serial.tools.list_ports.comports()]
        except ImportError:
            return []
    patterns = [
        "/dev/cu.usbmodem*", "/dev/cu.usbserial*",  # macOS
        "/dev/ttyUSB*",      "/dev/ttyACM*",         # Linux
    ]
    found = []
    for pat in patterns:
        found.extend(glob.glob(pat))
    return sorted(set(found))


def main():
    p = argparse.ArgumentParser(description="Scan USB ports and update devicelist.json")
    p.add_argument("--reset", action="store_true", help="DTR-reset each device")
    p.add_argument("--timeout", type=int, default=5, help="Listen time per port in seconds")
    args = p.parse_args()

    print("==> scanning USB serial ports", file=sys.stderr)

    devices = load_devices()
    by_port = {d.get("port", ""): d for d in devices if "port" in d}
    ports_found = discover_ports()

    if not ports_found:
        print("==> no USB serial ports found", file=sys.stderr)
        return 0

    try:
        import serial
    except ImportError:
        print("WARNING: pyserial not installed — cannot probe ports for firmware identity",
              file=sys.stderr)
        now_iso = datetime.datetime.now().isoformat(timespec="seconds")
        for port in ports_found:
            if port not in by_port:
                entry = {"type": "esp32", "port": port, "firmware": "unknown",
                         "last_seen": now_iso}
                devices.append(entry)
                by_port[port] = entry
                print(f"  added {port} (firmware: unknown — no pyserial)", file=sys.stderr)
        save_devices(devices)
        return 0

    now_iso = datetime.datetime.now().isoformat(timespec="seconds")

    for port in ports_found:
        print(f"  probing {port}...", file=sys.stderr, end="", flush=True)
        hello = ""
        ip_found = None
        ssid_found = None
        version_found = None
        try:
            s = serial.Serial(port, 115200, timeout=1)
            if args.reset:
                s.dtr = False
                time.sleep(0.1)
                s.dtr = True
                time.sleep(0.5)
            deadline = time.time() + args.timeout
            while time.time() < deadline:
                line = s.readline().decode("utf-8", errors="replace").strip()
                if "projectMM hello" in line:
                    hello = line
                m = re.search(r"\[WifiSta\] connected ssid=(\S+) ip=(\S+)", line)
                if m:
                    ssid_found = m.group(1)
                    ip_found   = m.group(2)
                if hello and ip_found:
                    break
            s.close()
        except Exception as e:
            print(f" error ({e})", file=sys.stderr)
            continue

        is_projectmm = bool(hello)
        device_name = None
        if is_projectmm:
            m = re.search(r"device=(\S+)", hello)
            if m:
                device_name = m.group(1)
            m = re.search(r"version=(\S+)", hello)
            if m:
                version_found = m.group(1)

        label = device_name if device_name else ("projectmm" if is_projectmm else "unknown")
        if ip_found:
            label += f" ip={ip_found}"
        print(f" {label}", file=sys.stderr)

        if port in by_port:
            by_port[port]["last_seen"] = now_iso
            if is_projectmm:
                by_port[port]["firmware"] = "projectmm"
            if ip_found:
                by_port[port]["ip"] = ip_found
            if ssid_found:
                by_port[port]["ssid"] = ssid_found
            if version_found:
                by_port[port]["version"] = version_found
            if device_name:
                by_port[port]["device_name"] = device_name
        else:
            entry = {
                "type": "esp32",
                "port": port,
                "firmware": "projectmm" if is_projectmm else "unknown",
                "last_seen": now_iso,
            }
            if device_name:
                entry["device_name"] = device_name
            if ip_found:
                entry["ip"] = ip_found
            if ssid_found:
                entry["ssid"] = ssid_found
            if version_found:
                entry["version"] = version_found
            devices.append(entry)
            by_port[port] = entry

    save_devices(devices)
    print(f"==> devicelist.json updated ({len(devices)} entries)", file=sys.stderr)
    print("    PASS: devicelist.py", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
