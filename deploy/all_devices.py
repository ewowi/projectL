#!/usr/bin/env python3
"""deploy/all_devices.py — hardware pipeline: build + flash + run + live test.

Usage: uv run deploy/all_devices.py [--flashfs] [--help]

Runs the hardware pipeline against all test:true ESP32 devices:
  1. deploy/build.py -target <env>    (once per unique ESP32 env)
  2. deploy/flash.py
  3. deploy/flashfs.py                (only with --flashfs)
  4. wait 5 s for USB re-enumeration
  5. deploy/run.py mem capture        (-type esp32 --monitor 25 --reset)
  6. wait for ESP32 devices to respond via HTTP
  7. deploy/run.py                    (verify all test:true devices)
  8. deploy/livetest.py -type esp32
  9. deploy/summarise.py

Requires hardware to be attached. Not suitable for CI without a HIL rig.

Options:
  --flashfs   Also flash the LittleFS filesystem image after firmware.
"""
import sys

sys.dont_write_bytecode = True

import argparse
import subprocess
import time

sys.path.insert(0, ".")
from deploy._lib import run_step, select, wait_for_esp32s


def main():
    parser = argparse.ArgumentParser(
        description="Hardware pipeline: build + flash + run + live test"
    )
    parser.add_argument(
        "--flashfs",
        action="store_true",
        help="Also flash the LittleFS filesystem image after firmware.",
    )
    args = parser.parse_args()

    py = ["uv", "run"]

    esp32_envs = sorted({
        d["env"]
        for d in select({}, default_test_true=True)
        if d.get("type") == "esp32" and d.get("env")
    })
    print(f"==> all_devices.py: ESP32 envs: {' '.join(esp32_envs) or '(none)'}", file=sys.stderr)

    passed = failed = 0

    def step(desc, cmd):
        nonlocal passed, failed
        if run_step(desc, cmd):
            passed += 1
        else:
            failed += 1

    for env in esp32_envs:
        step(f"build {env}", py + ["deploy/build.py", "-target", env])

    step("flash all esp32", py + ["deploy/flash.py"])

    if args.flashfs:
        step("flashfs", py + ["deploy/flashfs.py"])

    print("==> waiting 5 s for USB ports to re-enumerate after flash...", file=sys.stderr)
    time.sleep(5)

    step(
        "mem capture",
        py + ["deploy/run.py", "-type", "esp32", "-test", "true", "--monitor", "25", "--reset"],
    )

    wait_for_esp32s()

    step("run all", py + ["deploy/run.py"])
    step("livetest esp32", py + ["deploy/livetest.py", "-type", "esp32"])

    print(file=sys.stderr)
    subprocess.run(py + ["deploy/summarise.py"])

    print(file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)
    print(f"  all_devices.py: {passed} passed, {failed} failed", file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)

    try:
        print(open("docs/status/deploy-summary.md").read(), file=sys.stderr)
    except Exception:
        pass

    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
