#!/usr/bin/env python3
"""deploy/buildToRun_esp32.py — fast ESP32 cycle: build + flash + run.

Usage: uv run deploy/buildToRun_esp32.py [--flashfs] [--group <name>] [--workers N] [--help]

Steps (no live tests):
  1. deploy/build.py -target <env>    (once per unique ESP32 env)
  2. deploy/flash.py
  3. deploy/flashfs.py                (only with --flashfs)
  4. wait 5 s for USB re-enumeration
  5. deploy/run.py mem capture        (-type esp32 --monitor 25 --reset)
  6. wait for ESP32 devices to respond via HTTP
  7. deploy/run.py                    (verify all test:true devices)
  8. deploy/summarise.py

Requires hardware attached. Use this to quickly flash and verify devices.
Run live_esp32.py for live tests, or all.py for the full pipeline.

Options:
  --flashfs        Also flash the LittleFS filesystem image after firmware.
  --group <name>   Limit to devices in this group (default: all test:true).
  --workers N      Parallel flash workers (default: 4).
"""
import sys

sys.dont_write_bytecode = True

import argparse
import time

sys.path.insert(0, ".")
from deploy._lib import run_step, select, wait_for_esp32s


def main():
    parser = argparse.ArgumentParser(
        description="Fast ESP32 cycle: build + flash + run"
    )
    parser.add_argument("--flashfs", action="store_true",
                        help="Also flash the LittleFS filesystem image after firmware.")
    parser.add_argument("--group", default=None,
                        help="Limit to devices in this group (default: all test:true).")
    parser.add_argument("--workers", "-w", type=int, default=4,
                        help="Parallel flash workers (default: 4).")
    args = parser.parse_args()

    py = ["uv", "run"]
    group_filter = {"group": args.group} if args.group else {}
    workers_args = ["--workers", str(args.workers)]

    esp32_candidates = select(group_filter, default_test_true=True, connected_only=True)
    esp32_envs = sorted({
        d["env"]
        for d in esp32_candidates
        if d.get("type") == "esp32" and d.get("env")
    })
    print(f"==> buildToRun_esp32.py: ESP32 envs: {' '.join(esp32_envs) or '(none)'}",
          file=sys.stderr)

    build_steps  = [f"build {env}" for env in esp32_envs]
    fixed_steps  = ["flash all esp32"]
    if args.flashfs:
        fixed_steps += ["flashfs"]
    fixed_steps += ["mem capture", "run all", "summarise"]
    STEPS = build_steps + fixed_steps
    total = len(STEPS)
    counter = [0]

    print(f"==> buildToRun_esp32.py: {total} steps: {' → '.join(STEPS)}", file=sys.stderr)

    passed = failed = 0

    def step(desc, cmd):
        nonlocal passed, failed
        counter[0] += 1
        print(f"\n[{counter[0]}/{total}] {desc}", file=sys.stderr)
        if run_step(desc, cmd):
            passed += 1
        else:
            failed += 1

    for env in esp32_envs:
        step(f"build {env}", py + ["deploy/build.py", "-target", env])

    flash_cmd = py + ["deploy/flash.py", "--connected"] + workers_args
    if args.group:
        flash_cmd += ["-group", args.group]
    step("flash all esp32", flash_cmd)

    if args.flashfs:
        step("flashfs", py + ["deploy/flashfs.py"])

    print("==> waiting 5 s for USB ports to re-enumerate after flash...", file=sys.stderr)
    time.sleep(5)

    step("mem capture",
         py + ["deploy/run.py", "-type", "esp32", "--connected", "--monitor", "25", "--reset"])

    wait_for_esp32s(connected_only=True)

    step("run all",   py + ["deploy/run.py", "--connected"])
    step("summarise", py + ["deploy/summarise.py"])

    print(file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)
    print(f"  buildToRun_esp32.py: {passed} passed, {failed} failed", file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)

    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
