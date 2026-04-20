#!/usr/bin/env python3
"""deploy/wifi.py — manage WiFi credentials in secrets/wifi.json.

Usage: python3 deploy/wifi.py [--ssid <ssid>] [--password <pw>] [--show]

  --ssid <ssid>          WiFi network name
  --password <password>  WiFi password
  --show                 Print current credentials (password masked) and exit

Writes secrets/wifi.json. Use deploy/flashfs.py --wifi to bake credentials
into a LittleFS image and flash to devices.
If called with no args, prints current credentials (same as --show).
"""
import sys
sys.dont_write_bytecode = True

import argparse, json
from pathlib import Path

WIFI_FILE = Path("secrets/wifi.json")


def main():
    p = argparse.ArgumentParser(description="Manage WiFi credentials")
    p.add_argument("--ssid", default="")
    p.add_argument("--password", default="")
    p.add_argument("--show", action="store_true")
    args = p.parse_args()

    if args.show or (not args.ssid and not args.password):
        if not WIFI_FILE.exists():
            print(f"==> {WIFI_FILE} not found (copy secrets/wifi.json.template to get started)",
                  file=sys.stderr)
            return 0
        c = json.loads(WIFI_FILE.read_text())
        pw = c.get("password", "")
        print(f"  ssid:     {c.get('ssid', '(not set)')}")
        print(f"  password: {'*' * len(pw) if pw else '(not set)'}")
        return 0

    if not args.ssid and not args.password:
        print("ERROR: --ssid and/or --password required", file=sys.stderr)
        return 1

    WIFI_FILE.parent.mkdir(parents=True, exist_ok=True)
    existing = {}
    if WIFI_FILE.exists():
        try:
            existing = json.loads(WIFI_FILE.read_text())
        except Exception:
            pass

    if args.ssid:
        existing["ssid"] = args.ssid
    if args.password:
        existing["password"] = args.password

    WIFI_FILE.write_text(json.dumps(existing, indent=2))
    pw = existing.get("password", "")
    print(f"  wrote {WIFI_FILE}")
    print(f"  ssid:     {existing.get('ssid', '(not set)')}")
    print(f"  password: {'*' * len(pw) if pw else '(not set)'}")
    print(f"  => run deploy/flashfs.py --wifi to bake into LittleFS and flash")
    return 0


if __name__ == "__main__":
    sys.exit(main())
