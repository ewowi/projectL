#!/usr/bin/env python3
"""deploy/livetest.py — run live REST tests against matching devices.

Usage: python3 deploy/livetest.py [-<field> <value> ...] [--workers N] [--help]

Device selection (any field from devicelist.json):
  -type pc                 PC only
  -type esp32              all test:true ESP32 devices
  -mac <mac>               single ESP32 by MAC
  -ip  <ip>                single device by IP
  -env <env>               all test:true devices with this env
  -group <name>            all test:true devices in this group
  -device_name <name>      single device by name
  (no args)                all test:true devices (PC + ESP32)

Options:
  --workers N              parallel ESP32 test workers (default: 4)

PC: starts the server, waits for it to be ready, runs live tests, stops server.
ESP32: requires device to be running (no flash step).

Log: deploy/live/live-<env>-MM-<last4>.log  (ESP32)
     deploy/live/live-pc.log                (PC)
"""
import sys

sys.dont_write_bytecode = True

import argparse
import json
import subprocess
import time
import urllib.error
import urllib.request
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

sys.path.insert(0, ".")
from deploy._lib import parse_filters, select


def _rest(base: str, method: str, path: str, body: dict = None) -> dict:
    url = base + path
    data = json.dumps(body).encode() if body else None
    req = urllib.request.Request(url, data=data, method=method)
    if data:
        req.add_header("Content-Type", "application/json")
    try:
        with urllib.request.urlopen(req, timeout=10) as r:
            return json.loads(r.read().decode())
    except Exception as e:
        return {"ok": False, "error": str(e)}


def _health(base: str, module_id: str) -> dict:
    data = _rest(base, "GET", "/api/system")
    for m in data.get("modules", []):
        if m["id"] == module_id:
            h = m.get("health", "")
            result: dict = {}
            for part in h.split():
                if "=" in part:
                    k, _, v = part.partition("=")
                    try:
                        result[k] = int(v)
                    except ValueError:
                        result[k] = v
            return result
    return {}


def run_two_device_artnet_test(devices: list, log_path: Path) -> bool:
    """
    Cross-device Art-Net test: PC sends broadcast, ESP32 receives.
    Returns True if passed.
    """
    pc     = next((d for d in devices if d.get("type") == "pc"), None)
    esp    = next((d for d in devices if d.get("type") == "esp32"
                   and d.get("ip") and d.get("test")), None)
    if not pc or not esp:
        print("  SKIP two-device Art-Net test: need both PC and an ESP32 with ip", flush=True)
        return True  # not a failure — just not applicable

    esp_ip = esp["ip"]
    pc_base  = "http://localhost:80"
    esp_base = f"http://{esp_ip}:80"

    print("\n── test_artnet_two_device ──────────────────────────────────────", flush=True)
    print(f"   PC ({pc_base}) → ArtNetOut broadcast → ESP32 ({esp_base}) ArtNetIn", flush=True)

    lines = []

    def check(cond: bool, desc: str, detail: str = "") -> bool:
        label = "✓" if cond else "✗"
        suffix = f"  [{detail}]" if detail else ""
        msg = f"    {label}  {desc}{suffix}"
        print(msg, flush=True)
        lines.append(msg)
        return cond

    passed = True

    # ── PC sender ─────────────────────────────────────────────────────────────
    _rest(pc_base, "POST", "/api/modules", {"type": "EffectsLayer", "id": "an_tx_eff"})
    _rest(pc_base, "POST", "/api/modules", {"type": "SineEffectModule", "id": "an_tx_sine",
                                             "parent_id": "an_tx_eff",
                                             "inputs": {"layer": "an_tx_eff"}})
    _rest(pc_base, "POST", "/api/modules", {"type": "DriverLayer",     "id": "an_tx_drv"})
    r = _rest(pc_base, "POST", "/api/modules", {"type": "ArtNetOutModule", "id": "an_out",
                                                  "parent_id": "an_tx_drv",
                                                  "inputs": {"layer": "an_tx_drv"}})
    passed &= check(r.get("ok"), "PC: add ArtNetOutModule", r.get("error", ""))

    # ── ESP32 receiver ────────────────────────────────────────────────────────
    _rest(esp_base, "POST", "/api/modules", {"type": "EffectsLayer",  "id": "an_rx_eff"})
    r = _rest(esp_base, "POST", "/api/modules", {"type": "ArtNetInModule", "id": "an_in",
                                                   "parent_id": "an_rx_eff",
                                                   "inputs": {"layer": "an_rx_eff"}})
    passed &= check(r.get("ok"), "ESP32: add ArtNetInModule", r.get("error", ""))

    time.sleep(5)  # allow several seconds of packet flow

    # ── Verify ────────────────────────────────────────────────────────────────
    out_h = _health(pc_base,  "an_out")
    passed &= check(out_h.get("packets_tx", 0) > 0,
                    "PC ArtNetOut sent packets",
                    f"packets_tx={out_h.get('packets_tx', 0)}")

    in_h = _health(esp_base, "an_in")
    passed &= check(in_h.get("packets_rx", 0) > 0,
                    "ESP32 ArtNetIn received packets",
                    f"packets_rx={in_h.get('packets_rx', 0)}")

    # ── Cleanup ───────────────────────────────────────────────────────────────
    for mid in ("an_out", "an_tx_drv", "an_tx_sine", "an_tx_eff"):
        _rest(pc_base,  "DELETE", f"/api/modules/{mid}")
    for mid in ("an_in", "an_rx_eff"):
        _rest(esp_base, "DELETE", f"/api/modules/{mid}")

    log_path.parent.mkdir(parents=True, exist_ok=True)
    log_path.write_text("\n".join(lines) + f"\n{'PASS' if passed else 'FAIL'}: two-device Art-Net\n")
    return passed


def _run_esp32_test(d: dict) -> bool:
    """Run live_suite.py on a single ESP32 device. Returns True on success."""
    import shutil
    ip          = d.get("ip", "")
    env         = d.get("env", "pc")
    mac_raw     = d.get("mac", "").replace(":", "")
    mac_id      = "MM-" + mac_raw[-4:].upper() if mac_raw else "unknown"
    device_name = d.get("device_name", ip)

    if not ip:
        print(f"  SKIP {device_name}: no ip in devicelist.json", flush=True)
        return True  # skip is not a failure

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
        shutil.copy2(out_path, last_good)
        print(f"  PASS: live test [{device_name}]", flush=True)
        return True
    else:
        if out_path.exists():
            out_path.unlink()
        print(f"  FAIL: live test [{device_name}] (see {log_path})", flush=True)
        return False


def _merge_results(all_passed: bool) -> None:
    """Merge per-device result files into deploy/live/live-results-all.json."""
    import shutil
    import time as _time
    live_dir = Path("deploy/live")
    entries = []
    for d in select({}, default_test_true=True):
        dtype   = d.get("type", "esp32")
        env     = d.get("env", "pc")
        mac_raw = d.get("mac", "").replace(":", "")
        mac_id  = "MM-" + mac_raw[-4:].upper() if mac_raw else "unknown"
        label   = d.get("device_name", env)
        if dtype == "pc":
            cur  = live_dir / "live-results-pc.json"
            last = live_dir / "live-results-pc-last-good.json"
        else:
            cur  = live_dir / f"live-results-{env}-{mac_id}.json"
            last = live_dir / f"live-results-{env}-{mac_id}-last-good.json"
        for path, current in [(cur, True), (last, False)]:
            if path.exists():
                try:
                    r = json.load(open(path))
                    entries.append({"label": label, "current": current,
                                    "type": dtype, "env": env, **r})
                    break
                except Exception:
                    pass
    all_path = live_dir / "live-results-all.json"
    all_last = live_dir / "live-results-all-last-good.json"
    merged = {"timestamp": _time.strftime("%Y-%m-%dT%H:%M:%S"), "devices": entries}
    with open(all_path, "w") as f:
        json.dump(merged, f, indent=2)
    print(f"  wrote {all_path}", flush=True)
    if all_passed:
        shutil.copy2(all_path, all_last)


def main():
    p = argparse.ArgumentParser(description="Run live REST tests", add_help=False)
    p.add_argument("--help", "-h", action="store_true")
    p.add_argument("--workers", "-w", type=int, default=4,
                   help="Parallel ESP32 test workers (default: 4)")
    args, rest = p.parse_known_args()
    if args.help:
        print(__doc__)
        return 0

    filters = parse_filters(rest)
    devices = select(filters, default_test_true=not (set(filters) - {"type", "group"}))

    if not devices:
        print("==> no matching devices in devicelist.json", file=sys.stderr)
        return 0

    print(f"==> livetest: {len(devices)} device(s) matched (workers={args.workers})", file=sys.stderr)
    Path("deploy/live").mkdir(parents=True, exist_ok=True)

    pass_count = fail_count = 0

    pc_device = next((d for d in devices if d.get("type") == "pc"), None)
    esp_devices = [d for d in devices if d.get("type") != "pc"]

    if pc_device:
        import shutil
        log_path = Path("deploy/live/live-pc.log")
        out_path = Path("deploy/live/live-results-pc.json")
        print(f"  ==> live test [PC / localhost] -> {log_path}", flush=True)

        win = sys.platform == "win32"
        binary = Path("deploy/build/pc/projectMM") if not win else Path("deploy/build/pc/projectMM.exe")
        if not binary.exists():
            print(f"  FAIL PC: {binary} not found — run deploy/build.py -target pc", flush=True)
            fail_count += 1
        else:
            binary_abs = binary.resolve()
            cwd_pc = Path("deploy/build/pc")
            cwd_pc.mkdir(parents=True, exist_ok=True)
            (cwd_pc / "state").mkdir(exist_ok=True)
            with open(log_path, "w") as logf:
                srv = subprocess.Popen([str(binary_abs), "--count", "999999999"],
                                       stdout=logf, stderr=logf, cwd=str(cwd_pc))
            time.sleep(2)

            # PC live suite
            ret = subprocess.run(
                [sys.executable, "deploy/live_suite.py", "--host", "localhost",
                 "--out", str(out_path)]
            )

            # Delete all transient modules from the PC server (test5 Art-Net broadcast)
            # before running ESP32 tests — otherwise UDP broadcasts flood the WiFi and
            # cause ESP32 HTTP timeouts.
            from deploy.live_suite import Client
            _pc = Client("http://localhost:80")
            _pc.delete_all_modules()
            del _pc

            # ESP32 tests run while PC is up so device discovery can find a peer
            with ThreadPoolExecutor(max_workers=args.workers) as pool:
                futures = [pool.submit(_run_esp32_test, d) for d in esp_devices]
                for future in as_completed(futures):
                    if future.result():
                        pass_count += 1
                    else:
                        fail_count += 1

            # Two-device cross-test while PC server is still up
            two_dev_log = Path("deploy/live/live-two-device-artnet.log")
            ok = run_two_device_artnet_test(devices, two_dev_log)
            if ok:
                pass_count += 1
            else:
                fail_count += 1

            srv.terminate()
            try:
                srv.wait(timeout=5)
            except subprocess.TimeoutExpired:
                srv.kill()

            last_good = out_path.with_name(out_path.stem + "-last-good.json")
            if ret.returncode == 0:
                print("  PASS: live test [PC]", flush=True)
                with open(log_path, "a") as f:
                    f.write("\nPASS: live test [PC]\n")
                shutil.copy2(out_path, last_good)
                pass_count += 1
            else:
                if out_path.exists():
                    out_path.unlink()
                print(f"  FAIL: live test [PC] (see {log_path})", flush=True)
                with open(log_path, "a") as f:
                    f.write("\nFAIL: live test [PC]\n")
                fail_count += 1
    else:
        # No PC in device list — run ESP32 tests directly (no peer discovery expected)
        with ThreadPoolExecutor(max_workers=args.workers) as pool:
            futures = [pool.submit(_run_esp32_test, d) for d in esp_devices]
            for future in as_completed(futures):
                if future.result():
                    pass_count += 1
                else:
                    fail_count += 1

    _merge_results(all_passed=(fail_count == 0))
    print(f"\n=== livetest.py: {pass_count} passed, {fail_count} failed ===", flush=True)
    return 1 if fail_count > 0 else 0


if __name__ == "__main__":
    sys.exit(main())
