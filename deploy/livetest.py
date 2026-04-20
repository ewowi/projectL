#!/usr/bin/env python3
"""deploy/livetest.py — run live REST tests against matching devices.

Usage: python3 deploy/livetest.py [-<field> <value> ...] [--help]

Device selection (any field from devicelist.json):
  -type pc                 PC only
  -type esp32              all test:true ESP32 devices
  -mac <mac>               single ESP32 by MAC
  -ip  <ip>                single device by IP
  -env <env>               all test:true devices with this env
  -device_name <name>      single device by name
  (no args)                all test:true devices (PC + ESP32)

PC: starts the server, waits for it to be ready, runs live tests, stops server.
ESP32: requires device to be running (no flash step).

Log: deploy/live/live-<env>-MM-<last4>.log  (ESP32)
     deploy/live/live-pc.log                (PC)
"""
import sys
sys.dont_write_bytecode = True

import argparse, subprocess, time
from pathlib import Path

sys.path.insert(0, ".")
from deploy._lib import select, parse_filters


def main():
    p = argparse.ArgumentParser(description="Run live REST tests", add_help=False)
    p.add_argument("--help", "-h", action="store_true")
    args, rest = p.parse_known_args()
    if args.help:
        print(__doc__)
        return 0

    filters = parse_filters(rest)
    devices = select(filters, default_test_true=not filters)

    if not devices:
        print("==> no matching devices in devicelist.json", file=sys.stderr)
        return 0

    print(f"==> livetest: {len(devices)} device(s) matched", file=sys.stderr)
    Path("deploy/live").mkdir(parents=True, exist_ok=True)

    pass_count = fail_count = 0

    for d in devices:
        dtype       = d.get("type", "esp32")
        ip          = d.get("ip", "")
        env         = d.get("env", "pc")
        mac_raw     = d.get("mac", "").replace(":", "")
        mac_id      = "MM-" + mac_raw[-4:].upper() if mac_raw else "unknown"
        device_name = d.get("device_name", ip)

        if dtype == "pc":
            log_path = Path("deploy/live/live-pc.log")
            out_path = Path("deploy/live/live-results-pc.json")
            print(f"  ==> live test [PC / localhost] -> {log_path}", flush=True)

            win = sys.platform == "win32"
            binary = Path("deploy/build/pc/projectMM") if not win else Path("deploy/build/pc/projectMM.exe")
            if not binary.exists():
                print(f"  FAIL PC: {binary} not found — run deploy/build.py -target pc", flush=True)
                fail_count += 1
                continue

            binary_abs = binary.resolve()
            cwd_pc = Path("deploy/build/pc")
            cwd_pc.mkdir(parents=True, exist_ok=True)
            (cwd_pc / "state").mkdir(exist_ok=True)
            with open(log_path, "w") as logf:
                srv = subprocess.Popen([str(binary_abs), "--count", "999999999"],
                                       stdout=logf, stderr=logf, cwd=str(cwd_pc))
            time.sleep(2)

            ret = subprocess.run(
                [sys.executable, "deploy/live_suite.py", "--host", "localhost",
                 "--out", str(out_path)]
            )
            srv.terminate()
            try:
                srv.wait(timeout=5)
            except subprocess.TimeoutExpired:
                srv.kill()

            last_good = out_path.with_name(out_path.stem + "-last-good.json")
            if ret.returncode == 0:
                print(f"  PASS: live test [PC]", flush=True)
                with open(log_path, "a") as f:
                    f.write("\nPASS: live test [PC]\n")
                import shutil; shutil.copy2(out_path, last_good)
                pass_count += 1
            else:
                if out_path.exists():
                    out_path.unlink()
                print(f"  FAIL: live test [PC] (see {log_path})", flush=True)
                with open(log_path, "a") as f:
                    f.write("\nFAIL: live test [PC]\n")
                fail_count += 1

        else:
            if not ip:
                print(f"  SKIP {device_name}: no ip in devicelist.json", flush=True)
                continue
            log_path = Path(f"deploy/live/live-{env}-{mac_id}.log")
            out_path = Path(f"deploy/live/live-results-{env}-{mac_id}.json")
            print(f"  ==> live test [{device_name} / {ip}] -> {log_path}", flush=True)

            with open(log_path, "w") as logf:
                ret = subprocess.run(
                    [sys.executable, "deploy/live_suite.py", "--host", ip,
                     "--out", str(out_path)],
                    stdout=logf, stderr=logf
                )
            last_good = out_path.with_name(out_path.stem + "-last-good.json")
            if ret.returncode == 0:
                import shutil; shutil.copy2(out_path, last_good)
                print(f"  PASS: live test [{device_name}]", flush=True)
                pass_count += 1
            else:
                if out_path.exists():
                    out_path.unlink()
                print(f"  FAIL: live test [{device_name}] (see {log_path})", flush=True)
                fail_count += 1

    print(f"\n=== livetest.py: {pass_count} passed, {fail_count} failed ===", flush=True)
    return 1 if fail_count > 0 else 0


if __name__ == "__main__":
    sys.exit(main())
