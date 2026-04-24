#!/usr/bin/env python3
"""deploy/run.py — verify devices are running via /api/system (HTTP) or serial.

Usage: python3 deploy/run.py [-<field> <value> ...] [--lines <n>] [--help]

Device selection (any field from devicelist.json):
  -type pc                 PC only
  -type esp32              all test:true ESP32 devices
  -mac <mac>               single ESP32 by MAC
  -ip  <ip>                single device by IP
  -port <path>             single device by serial port
  -env <env>               all test:true devices with this env
  -device_name <name>      single device by name
  (no args)                all test:true devices (PC + ESP32)

  --lines <n>    Serial lines to capture when no IP available (default: 50)

ESP32: prefers HTTP /api/system if ip present, else falls back to serial.
PC:    starts build/pc/projectMM, hits /api/system, stops server.

Log: deploy/run/run-<env>-MM-<last4>.log  (ESP32)
     deploy/run/run-pc.log                (PC)
"""
import sys

sys.dont_write_bytecode = True

import argparse
import subprocess
import time
from pathlib import Path
from urllib.request import urlopen

sys.path.insert(0, ".")
from deploy._lib import parse_filters, select


def main():
    p = argparse.ArgumentParser(description="Verify devices are running", add_help=False)
    p.add_argument("--help", "-h", action="store_true")
    p.add_argument("--lines", type=int, default=50)
    args, rest = p.parse_known_args()
    if args.help:
        print(__doc__)
        return 0

    filters = parse_filters(rest)
    devices = select(filters, default_test_true=not filters)

    if not devices:
        print("==> no matching devices in devicelist.json", file=sys.stderr)
        return 0

    print(f"==> run: {len(devices)} device(s) matched", file=sys.stderr)
    Path("deploy/run").mkdir(parents=True, exist_ok=True)

    pass_count = fail_count = 0

    for d in devices:
        dtype   = d.get("type", "esp32")
        env     = d.get("env", "pc")
        mac_raw = d.get("mac", "").replace(":", "")
        mac_id  = "MM-" + mac_raw[-4:].upper() if mac_raw else "unknown"
        name    = d.get("device_name", env)

        # ── PC ────────────────────────────────────────────────────────────────
        if dtype == "pc":
            log_path = Path("deploy/run/run-pc.log")
            print(f"  ==> run [PC / localhost] -> {log_path}", flush=True)
            win = sys.platform == "win32"
            binary = Path("deploy/build/pc/projectMM") if not win else Path("deploy/build/pc/projectMM.exe")
            if not binary.exists():
                print(f"  FAIL PC: {binary} not found", flush=True)
                fail_count += 1
                continue

            binary_abs = binary.resolve()
            cwd_pc = Path("deploy/build/pc")
            cwd_pc.mkdir(parents=True, exist_ok=True)
            (cwd_pc / "state").mkdir(exist_ok=True)

            # Kill any leftover instance before starting a fresh one.
            if sys.platform == "win32":
                subprocess.run(["taskkill", "/F", "/IM", "projectMM.exe"],
                               capture_output=True)
            else:
                subprocess.run(["pkill", "-f", "projectMM"], capture_output=True)
            time.sleep(0.5)

            with open(log_path, "w") as logf:
                srv = subprocess.Popen([str(binary_abs), "--count", "999999999"],
                                       stdout=logf, stderr=logf, cwd=str(cwd_pc))
            time.sleep(2)

            try:
                resp = urlopen("http://localhost:80/api/system", timeout=5)
                body = resp.read().decode()
                with open(log_path, "a") as logf:
                    logf.write("\n--- /api/system ---\n")
                    logf.write(body + "\nPASS: run\n")
                print("  PASS: run [PC]", flush=True)
                pass_count += 1
            except Exception as e:
                with open(log_path, "a") as logf:
                    logf.write(f"\nFAIL: run ({e})\n")
                print(f"  FAIL PC: /api/system error: {e}", flush=True)
                fail_count += 1
            finally:
                srv.terminate()
                try:
                    srv.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    srv.kill()

        # ── ESP32 ─────────────────────────────────────────────────────────────
        else:
            port = d.get("port", "")
            ip   = d.get("ip", "")
            log_path = Path(f"deploy/run/run-{env}-{mac_id}.log")

            if ip:
                print(f"  ==> run [{name} / {ip}] -> {log_path}", flush=True)
                try:
                    resp = urlopen(f"http://{ip}:80/api/system", timeout=5)
                    body = resp.read().decode()
                    log_path.write_text(f"--- /api/system [{name}] ---\n{body}\nPASS: run\n")
                    print(f"  PASS: run [{name}]", flush=True)
                    pass_count += 1
                except Exception as e:
                    log_path.write_text(f"FAIL: /api/system error: {e}\n")
                    print(f"  FAIL [{name}]: /api/system error: {e}", flush=True)
                    fail_count += 1

            elif port:
                print(f"  ==> run [{name} / {port}] {args.lines} lines -> {log_path}", flush=True)
                try:
                    import serial
                except ImportError:
                    print("  ERROR: pyserial not installed", flush=True)
                    fail_count += 1
                    continue

                collected = []
                try:
                    s = serial.Serial(port, 115200, timeout=2)
                    deadline = time.time() + args.lines * 0.5
                    while len(collected) < args.lines and time.time() < deadline:
                        line = s.readline().decode("utf-8", errors="replace").rstrip()
                        if line:
                            collected.append(line)
                    s.close()
                except Exception as e:
                    print(f"  ERROR reading {port}: {e}", flush=True)
                    fail_count += 1
                    continue

                log_path.write_text("\n".join(collected) + "\nPASS: run\n")
                print(f"  PASS: run [{name}] ({len(collected)} lines)", flush=True)
                pass_count += 1
            else:
                print(f"  SKIP {name}: no ip or port in devicelist.json", flush=True)

    print(f"\n=== run.py: {pass_count} passed, {fail_count} failed ===", flush=True)
    return 1 if fail_count > 0 else 0


if __name__ == "__main__":
    sys.exit(main())
