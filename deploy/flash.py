#!/usr/bin/env python3
"""deploy/flash.py — flash pre-built firmware to matching ESP32 devices.

Usage: python3 deploy/flash.py [-<field> <value> ...] [--help]

Device selection (any field from devicelist.json):
  -mac <mac>               single device by MAC
  -ip  <ip>                single device by IP
  -port <path>             single device by serial port
  -env <env>               all test:true devices with this PlatformIO env
  -device_name <name>      single device by name
  (no args)                all test:true ESP32 devices

Requires firmware built by deploy/build.py -target <env>.
Log: deploy/flash/flash-<env>-MM-<last4>.log per device
"""
import sys

sys.dont_write_bytecode = True

import argparse
import json
import subprocess
from pathlib import Path

sys.path.insert(0, ".")
from deploy._lib import parse_filters, pio_paths, select


def filter_lines(output):
    """Remove 'Writing at' progress lines and collapse blank runs."""
    lines = [line for line in output.splitlines() if "Writing at " not in line]
    result = []
    for i, line in enumerate(lines):
        if line.strip() or (i == 0 or lines[i - 1].strip()):
            result.append(line)
    return "\n".join(result)


def main():
    p = argparse.ArgumentParser(description="Flash ESP32 devices", add_help=False)
    p.add_argument("--help", "-h", action="store_true")
    args, rest = p.parse_known_args()
    if args.help:
        print(__doc__)
        return 0

    filters = parse_filters(rest)
    if "type" not in filters:
        filters["type"] = "esp32"
    devices = select(filters, default_test_true=not (set(filters) - {"type"}))

    if not devices:
        print("==> no matching ESP32 devices in devicelist.json", file=sys.stderr)
        return 0

    print(f"==> flash: {len(devices)} device(s) matched", file=sys.stderr)
    Path("deploy/flash").mkdir(parents=True, exist_ok=True)

    paths = pio_paths()
    esptool = str(paths["esptool"])
    pass_count = fail_count = 0

    for d in devices:
        env     = d.get("env", "")
        port    = d.get("port", "")
        mac_raw = d.get("mac", "").replace(":", "")
        mac_id  = "MM-" + mac_raw[-4:].upper() if mac_raw else "unknown"
        name    = d.get("device_name", mac_id)

        if not env:
            print(f"  SKIP {name}: no env in devicelist.json", flush=True)
            continue
        if not port:
            print(f"  SKIP {name}: no port in devicelist.json", flush=True)
            continue

        build_dir = Path(f"deploy/build/esp32/{env}")
        fa_path   = build_dir / "flash_args.json"
        if not fa_path.exists():
            print(f"  FAIL {name}: {fa_path} not found — run deploy/build.py -target {env}", flush=True)
            fail_count += 1
            continue

        fa         = json.loads(fa_path.read_text())
        chip       = fa.get("chip", "esp32")
        flash_mode = fa.get("flash_mode", "keep")
        flash_freq = fa.get("flash_freq", "keep")
        baud       = str(fa.get("baud", 460800))

        image_args = []
        missing = None
        for img in fa.get("images", []):
            bin_file = build_dir / img["file"]
            if not bin_file.exists():
                missing = bin_file
                break
            image_args += [img["offset"], str(bin_file)]

        if missing:
            print(f"  FAIL {name}: {missing} not found — rebuild with deploy/build.py -target {env}", flush=True)
            fail_count += 1
            continue

        log_path = Path(f"deploy/flash/flash-{env}-{mac_id}.log")
        print(f"  ==> flash [{name} / {env} on {port}] -> {log_path}", flush=True)

        cmd = [esptool,
               "--chip", chip, "--port", port, "--baud", baud,
               "write-flash", "--flash-mode", flash_mode,
               "--flash-freq", flash_freq, "--flash-size", "detect",
               ] + image_args
        result = subprocess.run(cmd, capture_output=True)
        output = (result.stdout + result.stderr).decode(errors="replace")
        filtered = filter_lines(output)

        if result.returncode == 0:
            log_path.write_text(filtered + "\nPASS: flash\n")
            print(f"  PASS: flash [{name}]", flush=True)
            pass_count += 1
        else:
            log_path.write_text(filtered + "\nFAIL: flash\n")
            print(f"  FAIL: flash [{name}] (see {log_path})", flush=True)
            fail_count += 1

    print(f"\n=== flash.py: {pass_count} passed, {fail_count} failed ===", flush=True)
    return 1 if fail_count > 0 else 0


if __name__ == "__main__":
    sys.exit(main())
