#!/usr/bin/env python3
"""deploy/all.py — full pipeline: build + test + live for PC and ESP32.

Usage: uv run deploy/all.py [--flashfs] [--help]

Delegates to:
  1. deploy/buildToRun_pc.py      PC: build + unit tests + run
  2. deploy/live_pc.py            PC: live tests + scenario baseline
  3. deploy/buildToRun_esp32.py   Hardware: build + flash + run (connected devices)
  4. deploy/live_esp32.py         Hardware: ESP32 live tests

Options:
  --flashfs   Pass --flashfs to buildToRun_esp32.py (also flash the LittleFS image).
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

    run(py + ["deploy/buildToRun_pc.py"])
    run(py + ["deploy/live_pc.py"])

    esp32_cmd = py + ["deploy/buildToRun_esp32.py"]
    if args.flashfs:
        esp32_cmd.append("--flashfs")
    run(esp32_cmd)

    run(py + ["deploy/live_esp32.py"])

    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
