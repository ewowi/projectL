#!/usr/bin/env python3
"""deploy/all.py — full pipeline: all_pc.py then all_devices.py.

Usage: uv run deploy/all.py [--flashfs] [--help]

Delegates to:
  1. deploy/all_pc.py          PC: build + unit tests + PC live tests
  2. deploy/all_devices.py     Hardware: build + flash + run + ESP32 live tests

Options:
  --flashfs   Pass --flashfs to all_devices.py (also flash the LittleFS image).
"""
import sys

sys.dont_write_bytecode = True

import argparse
import subprocess


def main():
    parser = argparse.ArgumentParser(description="Full pipeline: PC + devices")
    parser.add_argument(
        "--flashfs",
        action="store_true",
        help="Also flash the LittleFS filesystem image.",
    )
    args = parser.parse_args()

    py = ["uv", "run"]
    failed = 0

    def run(cmd):
        nonlocal failed
        if subprocess.run(cmd).returncode != 0:
            failed += 1

    run(py + ["deploy/all_pc.py"])

    devices_cmd = py + ["deploy/all_devices.py"]
    if args.flashfs:
        devices_cmd.append("--flashfs")
    run(devices_cmd)

    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
