#!/usr/bin/env python3
"""deploy/flashfs.py — build and flash LittleFS filesystem to matching ESP32 devices.

Usage: python3 deploy/flashfs.py [-<field> <value> ...] [--wifi] [--help]

Device selection (any field from devicelist.json):
  -mac <mac>               single device by MAC
  -ip  <ip>                single device by IP
  -port <path>             single device by serial port
  -env <env>               all test:true devices with this PlatformIO env
  -device_name <name>      single device by name
  (no args)                all test:true ESP32 devices

  --wifi   Verify data/state/sta1.json has credentials before flashing.
           WARNING: flashing LittleFS erases all device state.

Requires: deploy/build.py -target <env> must have run first (needs flash_args.json).
Log: deploy/flash/flashfs-<env>-MM-<last4>.log per device
"""
import sys

sys.dont_write_bytecode = True

import argparse
import csv
import json
import os
import subprocess
from pathlib import Path

sys.path.insert(0, ".")
from deploy._lib import parse_filters, pio_paths, select


def filter_lines(output):
    lines = [line for line in output.splitlines() if "Writing at " not in line]
    result = []
    for i, line in enumerate(lines):
        if line.strip() or (i == 0 or lines[i - 1].strip()):
            result.append(line)
    return "\n".join(result)


def fs_offset(env):
    csv_path = Path(f"partitions/{env}.csv")
    if not csv_path.exists():
        return "0x810000"
    with open(csv_path) as f:
        for row in csv.reader(r for r in f if not r.startswith("#")):
            row = [c.strip() for c in row]
            if len(row) >= 5 and row[2] in ("spiffs", "littlefs", "fat"):
                return row[3]
            if len(row) >= 5 and row[1] == "data" and row[2] not in ("nvs", "ota", "coredump"):
                return row[3]
    return "0x810000"


def main():
    p = argparse.ArgumentParser(description="Flash LittleFS to ESP32 devices", add_help=False)
    p.add_argument("--help", "-h", action="store_true")
    p.add_argument("--wifi", action="store_true")
    args, rest = p.parse_known_args()
    if args.help:
        print(__doc__)
        return 0

    # Verify WiFi credentials are present before flashing.
    if args.wifi:
        sta_file = Path("data/state/sta1.json")
        if not sta_file.exists():
            print("ERROR: --wifi given but data/state/sta1.json not found", file=sys.stderr)
            print("       run: python3 deploy/wifi.py --ssid <ssid> --password <pw>", file=sys.stderr)
            return 1
        creds = json.loads(sta_file.read_text())
        if not creds.get("ssid"):
            print("ERROR: data/state/sta1.json has no ssid set", file=sys.stderr)
            return 1
        print(f"==> WiFi credentials from data/state/sta1.json: ssid={creds['ssid']}", file=sys.stderr)

    filters = parse_filters(rest)
    if "type" not in filters:
        filters["type"] = "esp32"
    devices = select(filters, default_test_true=not (set(filters) - {"type"}))

    if not devices:
        print("==> no matching ESP32 devices in devicelist.json", file=sys.stderr)
        return 0

    print(f"==> flashfs: {len(devices)} device(s) matched", file=sys.stderr)
    Path("deploy/flash").mkdir(parents=True, exist_ok=True)

    paths = pio_paths()
    pio     = str(paths["pio"])
    esptool = str(paths["esptool"])
    boot_app0 = Path.home() / ".platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"
    proc_env = {**os.environ, "PATH": paths["env_path"]}

    pass_count = fail_count = 0
    built_envs = set()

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

        fa_path = Path(f"deploy/build/esp32/{env}/flash_args.json")
        if not fa_path.exists():
            print(f"  FAIL {name}: {fa_path} not found — run deploy/build.py -target {env}", flush=True)
            fail_count += 1
            continue

        fa        = json.loads(fa_path.read_text())
        chip      = fa.get("chip", "esp32")
        bl_offset = fa["images"][0]["offset"]
        baud      = str(fa.get("baud", 460800))
        build_dir = Path(f"deploy/build/esp32/{env}")

        # Build LittleFS image once per env.
        if env not in built_envs:
            print(f"  ==> buildfs [{env}]", flush=True)
            ret = subprocess.run([pio, "run", "--environment", env, "--target", "buildfs"],
                                 capture_output=True, env=proc_env)
            if ret.returncode != 0:
                print(f"  FAIL {name}: LittleFS build failed for {env}", flush=True)
                print(ret.stderr.decode(errors="replace")[-500:], flush=True)
                fail_count += 1
                continue
            built_envs.add(env)

        fs_bin  = Path(f".pio/build/{env}/littlefs.bin")
        fw_bin  = build_dir / f"projectMM-{env}.bin"
        bl_bin  = build_dir / "bootloader.bin"
        pt_bin  = build_dir / "partitions.bin"
        offset  = fs_offset(env)

        missing = next((p for p in (fs_bin, fw_bin, bl_bin, pt_bin, boot_app0) if not p.exists()), None)
        if missing:
            print(f"  FAIL {name}: {missing} not found", flush=True)
            fail_count += 1
            continue

        log_path = Path(f"deploy/flash/flashfs-{env}-{mac_id}.log")
        print(f"  ==> flashfs [{name} / {env} on {port}] fs@{offset} -> {log_path}", flush=True)

        cmd = [esptool,
               "--chip", chip, "--port", port, "--baud", baud,
               "--before", "default-reset", "--after", "hard-reset", "--no-stub",
               "write-flash", "--flash-mode", "keep", "--flash-freq", "keep",
               "--flash-size", "detect",
               offset,     str(fs_bin),
               bl_offset,  str(bl_bin),
               "0x8000",   str(pt_bin),
               "0xe000",   str(boot_app0),
               "0x10000",  str(fw_bin),
               ]
        # Stream to log file in real time; capture for filtering at the end.
        # capture_output=True with no timeout silently blocks for the full 4-min flash.
        raw_lines = []
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        with open(log_path, "w") as lf:
            for raw in proc.stdout:
                line = raw.decode(errors="replace")
                lf.write(line)
                raw_lines.append(line)
                if "Writing at" not in line:
                    print(f"    {line}", end="", flush=True)
        proc.wait()
        output = "".join(raw_lines)
        filtered = filter_lines(output)
        log_path.write_text(filtered + ("\nPASS: flashfs\n" if proc.returncode == 0 else "\nFAIL: flashfs\n"))

        if proc.returncode == 0:
            print(f"  PASS: flashfs [{name}]", flush=True)
            pass_count += 1
        else:
            print(f"  FAIL: flashfs [{name}] (see {log_path})", flush=True)
            fail_count += 1

    print(f"\n=== flashfs.py: {pass_count} passed, {fail_count} failed ===", flush=True)
    return 1 if fail_count > 0 else 0


if __name__ == "__main__":
    sys.exit(main())
