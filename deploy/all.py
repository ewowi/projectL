#!/usr/bin/env python3
"""deploy/all.py — full pipeline: build + test + flash + run + live test + summarise.

Usage: python3 deploy/all.py [--help]

Runs every deploy step against all test:true devices in deploy/devicelist.json:
  1. deploy/build.py -target pc
  2. deploy/unittest.py
  3. deploy/build.py -target <env>   (once per unique ESP32 env)
  4. deploy/flash.py                 (all test:true ESP32 devices)
  5. deploy/run.py                   (verify all test:true devices responding)
  6. deploy/livetest.py              (all test:true devices: PC + ESP32)
  7. deploy/summarise.py

Each step runs regardless of prior failures so the full summary is always
produced. Exit code is non-zero if any step failed.
"""
import sys

sys.dont_write_bytecode = True

import argparse
import subprocess
import time
from urllib.request import urlopen

sys.path.insert(0, ".")
from deploy._lib import select


def run_step(desc, cmd):
    print(file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)
    print(f"  {desc}", file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)
    result = subprocess.run(cmd)
    if result.returncode == 0:
        print(f"  => PASS: {desc}", file=sys.stderr)
        return True
    else:
        print(f"  => FAIL: {desc} (exit {result.returncode})", file=sys.stderr)
        return False


def wait_for_esp32s(timeout=60, interval=3):
    devs = [d for d in select({}, default_test_true=True)
            if d.get("type") == "esp32" and d.get("ip")]
    if not devs:
        return
    print("==> waiting for ESP32 devices to boot...", file=sys.stderr)
    deadline = time.time() + timeout
    pending = {d["ip"]: d.get("device_name", d["ip"]) for d in devs}
    while pending and time.time() < deadline:
        for ip in list(pending):
            try:
                urlopen(f"http://{ip}:80/api/system", timeout=2)
                print(f"  online: {pending.pop(ip)} ({ip})", flush=True)
            except Exception:
                pass
        if pending:
            time.sleep(interval)
    for ip, name in pending.items():
        print(f"  TIMEOUT: {name} ({ip}) did not respond within {timeout}s", flush=True)


def main():
    argparse.ArgumentParser(description="Full deploy pipeline").parse_args()

    py = [sys.executable]

    # Discover unique ESP32 envs from test:true devices.
    esp32_envs = sorted(set(
        d["env"] for d in select({}, default_test_true=True)
        if d.get("type") == "esp32" and d.get("env")
    ))
    print(f"==> deploy/all.py: PC + ESP32 envs: {' '.join(esp32_envs)}", file=sys.stderr)

    passed = failed = 0

    def step(desc, cmd):
        nonlocal passed, failed
        if run_step(desc, cmd):
            passed += 1
        else:
            failed += 1

    step("build pc",      py + ["deploy/build.py", "-target", "pc"])
    step("unittest",      py + ["deploy/unittest.py"])

    for env in esp32_envs:
        step(f"build {env}", py + ["deploy/build.py", "-target", env])

    step("flash all esp32", py + ["deploy/flash.py"])

    # Flash reboots the device; USB CDC/JTAG ports briefly disconnect and
    # re-enumerate.  A short wait lets the OS see the port again before serial
    # opens, which prevents serial.Serial() from throwing and leaving the mem
    # log stale.
    print("==> waiting 5s for USB ports to re-enumerate after flash...", file=sys.stderr)
    time.sleep(5)

    # Capture post-flash boot serial; -test true keeps unknown-firmware devices
    # out of the loop so we don't waste 20s on ports we don't own.
    # --reset reboots each device via DTR so MemBoot lines are always captured
    # (without it, healthy devices with frag<50% emit no MemLive warnings and
    # the mem log would not be written).
    step("mem capture",   py + ["deploy/run.py", "-type", "esp32", "-test", "true",
                                "--monitor", "25", "--reset"])

    wait_for_esp32s()

    step("run all",       py + ["deploy/run.py"])
    step("livetest all",  py + ["deploy/livetest.py"])

    print(file=sys.stderr)
    subprocess.run(py + ["deploy/summarise.py"])

    print(file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)
    print(f"  deploy/all.py: {passed} steps passed, {failed} failed", file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)

    try:
        print(open("docs/status/deploy-summary.md").read(), file=sys.stderr)
    except Exception:
        pass

    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
