#!/usr/bin/env python3
"""deploy/live_esp32.py — ESP32 live tests.

Usage: uv run deploy/live_esp32.py [--group <name>] [--workers N] [--help]

Steps:
  1. For each reachable test:true ESP32, run deploy/live.py --host <ip> in parallel.
  2. deploy/summarise.py

Requires devices to be flashed and reachable via HTTP.
Run buildToRun_esp32.py first if you need to build, flash, and verify before live tests.

Options:
  --group <name>   Limit to devices in this group (default: all test:true).
  --workers N      Parallel test workers (default: 4).
"""
import os
import subprocess
import sys
import urllib.request
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

sys.dont_write_bytecode = True

import argparse

sys.path.insert(0, ".")
from deploy._lib import run_step, select


def _run_one(d: dict) -> bool:
    """Run live.py against a single ESP32 device. Returns True on success."""
    import shutil
    ip          = d.get("ip", "")
    env         = d.get("env", "unknown")
    mac_raw     = d.get("mac", "").replace(":", "")
    mac_id      = "MM-" + mac_raw[-4:].upper() if mac_raw else "unknown"
    device_name = d.get("device_name", ip)

    if not ip:
        print(f"  SKIP {device_name}: no ip in devicelist.json", flush=True)
        return True

    # Probe before opening any output files — unreachable devices preserve last results
    try:
        urllib.request.urlopen(f"http://{ip}:80/api/system", timeout=5)
    except Exception as e:
        print(f"  SKIP [{device_name}]: unreachable ({e}) — previous results preserved", flush=True)
        return False

    log_path = Path(f"deploy/live/live-{env}-{mac_id}.log")
    out_path = Path(f"deploy/live/live-results-{env}-{mac_id}.json")
    print(f"  ==> live test [{device_name} / {ip}] -> {log_path}", flush=True)

    with open(log_path, "w", encoding="utf-8") as logf:
        ret = subprocess.run(
            [sys.executable, "deploy/live.py", "--host", ip, "--out", str(out_path)],
            stdout=logf, stderr=logf,
            env={**os.environ, "PYTHONUTF8": "1"},
        )

    last_good = out_path.with_name(out_path.stem + "-last-good.json")
    if ret.returncode == 0:
        shutil.copy2(out_path, last_good)
        print(f"  PASS: live test [{device_name}]", flush=True)
        return True
    else:
        print(f"  FAIL: live test [{device_name}] (see {log_path})", flush=True)
        return False


def main():
    parser = argparse.ArgumentParser(description="ESP32 live tests")
    parser.add_argument("--group", default=None,
                        help="Limit to devices in this group (default: all test:true).")
    parser.add_argument("--workers", "-w", type=int, default=4,
                        help="Parallel test workers (default: 4).")
    args = parser.parse_args()

    py = ["uv", "run"]
    group_filter = {"group": args.group} if args.group else {}

    devices = [d for d in select(group_filter, default_test_true=True)
               if d.get("type") == "esp32"]

    if not devices:
        print("==> no test:true ESP32 devices in devicelist.json", file=sys.stderr)
        return 0

    print(f"==> live_esp32.py: {len(devices)} device(s)", file=sys.stderr)
    Path("deploy/live").mkdir(parents=True, exist_ok=True)

    STEPS = ["live esp32", "summarise"]
    total = len(STEPS)
    counter = [0]

    print(f"==> live_esp32.py: {total} steps: {' → '.join(STEPS)}", file=sys.stderr)

    passed = failed = 0

    def step(desc, cmd):
        nonlocal passed, failed
        counter[0] += 1
        print(f"\n[{counter[0]}/{total}] {desc}", file=sys.stderr)
        if run_step(desc, cmd):
            passed += 1
        else:
            failed += 1

    counter[0] += 1
    print(f"\n[{counter[0]}/{total}] live esp32", file=sys.stderr)
    pass_count = fail_count = 0
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        futures = [pool.submit(_run_one, d) for d in devices]
        for future in as_completed(futures):
            if future.result():
                pass_count += 1
            else:
                fail_count += 1
    print(f"\n=== live_esp32.py devices: {pass_count} passed, {fail_count} failed ===",
          flush=True)
    if fail_count == 0:
        passed += 1
    else:
        failed += 1

    step("summarise", py + ["deploy/summarise.py"])

    print(file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)
    print(f"  live_esp32.py: {passed} passed, {failed} failed", file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)

    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
