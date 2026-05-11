#!/usr/bin/env python3
"""deploy/erase_flash.py — erase the full flash of matching ESP32 devices.

Usage: python3 deploy/erase_flash.py [-<field> <value> ...] [--help]

Device selection (any field from devicelist.json):
  -ip <ip>               single device by IP
  -port <path>           single device by serial port
  -env <env>             all test:true devices with this env
  -group <name>          all test:true devices in this group
  (no args)              all test:true ESP32 devices

WARNING: erases all firmware and filesystem. Re-flash firmware and LittleFS after.
"""
import sys

sys.dont_write_bytecode = True

import subprocess
from concurrent.futures import ThreadPoolExecutor, as_completed

sys.path.insert(0, ".")
from deploy._lib import parse_filters, pio_paths, select


def _erase_one(d: dict, esptool: str) -> bool:
    port = d.get("port", "")
    mac_raw = d.get("mac", "").replace(":", "")
    mac_id = "MM-" + mac_raw[-4:].upper() if mac_raw else "unknown"
    name = d.get("device_name", mac_id)

    if not port:
        print(f"  SKIP {name}: no port in devicelist.json", flush=True)
        return True

    print(f"  ==> erase_flash [{name} on {port}]", flush=True)
    result = subprocess.run(
        [esptool, "--port", port, "--chip", "auto", "erase_flash"],
        capture_output=True,
    )
    output = (result.stdout + result.stderr).decode(errors="replace")
    if result.returncode == 0:
        print(f"  PASS: erase_flash [{name}]", flush=True)
        return True
    else:
        print(output, flush=True)
        print(f"  FAIL: erase_flash [{name}]", flush=True)
        return False


def main():
    import argparse

    p = argparse.ArgumentParser(description="Erase ESP32 flash", add_help=False)
    p.add_argument("--help", "-h", action="store_true")
    p.add_argument("--workers", "-w", type=int, default=4)
    args, rest = p.parse_known_args()
    if args.help:
        print(__doc__)
        return 0

    filters = parse_filters(rest)
    if "type" not in filters:
        filters["type"] = "esp32"
    devices = select(filters)

    if not devices:
        print("==> no matching ESP32 devices in devicelist.json", file=sys.stderr)
        return 0

    print(f"==> erase_flash: {len(devices)} device(s) matched", flush=True)
    esptool = str(pio_paths()["esptool"])
    pass_count = fail_count = 0

    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        futures = {pool.submit(_erase_one, d, esptool): d for d in devices}
        for future in as_completed(futures):
            if future.result():
                pass_count += 1
            else:
                fail_count += 1

    print(f"\n=== erase_flash.py: {pass_count} passed, {fail_count} failed ===", flush=True)
    return 1 if fail_count > 0 else 0


if __name__ == "__main__":
    sys.exit(main())
