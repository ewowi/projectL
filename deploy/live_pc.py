#!/usr/bin/env python3
"""deploy/live_pc.py — PC live tests: start server, run live.py, scenario baseline.

Usage: uv run deploy/live_pc.py [--help]

Steps:
  1. Start PC server, run deploy/live.py --host localhost, stop server.
     If any test:true ESP32 is reachable, also runs the two-device Art-Net test.
  2. deploy/scenario.py --compare-baseline  (warning-only, non-fatal)
  3. deploy/summarise.py

Requires a PC build from deploy/build.py -target pc.
Run buildToRun_pc.py first if you need to build and verify before live tests.
"""
import json
import os
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

sys.dont_write_bytecode = True

import argparse

sys.path.insert(0, ".")
from deploy._lib import pc_platform, run_step, select

# ---------------------------------------------------------------------------
# REST helpers (used by the two-device Art-Net test)
# ---------------------------------------------------------------------------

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
            result: dict = {}
            for part in m.get("health", "").split():
                if "=" in part:
                    k, _, v = part.partition("=")
                    try:
                        result[k] = int(v)
                    except ValueError:
                        result[k] = v
            return result
    return {}


# ---------------------------------------------------------------------------
# Two-device cross-test
# ---------------------------------------------------------------------------

def _run_two_device_artnet_test(esp_ip: str, log_path: Path) -> bool:
    """PC sends Art-Net broadcast, ESP32 receives. Returns True if passed."""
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

    _rest(pc_base, "POST", "/api/modules", {"type": "EffectsLayer", "id": "an_tx_eff"})
    _rest(pc_base, "POST", "/api/modules", {"type": "SineEffectModule", "id": "an_tx_sine",
                                             "parent_id": "an_tx_eff",
                                             "inputs": {"layer": "an_tx_eff"}})
    _rest(pc_base, "POST", "/api/modules", {"type": "DriverLayer", "id": "an_tx_drv"})
    r = _rest(pc_base, "POST", "/api/modules", {"type": "ArtNetOutModule", "id": "an_out",
                                                  "parent_id": "an_tx_drv",
                                                  "inputs": {"layer": "an_tx_drv"}})
    passed &= check(r.get("ok"), "PC: add ArtNetOutModule", r.get("error", ""))

    _rest(esp_base, "POST", "/api/modules", {"type": "EffectsLayer", "id": "an_rx_eff"})
    r = _rest(esp_base, "POST", "/api/modules", {"type": "ArtNetInModule", "id": "an_in",
                                                   "parent_id": "an_rx_eff",
                                                   "inputs": {"layer": "an_rx_eff"}})
    passed &= check(r.get("ok"), "ESP32: add ArtNetInModule", r.get("error", ""))

    time.sleep(5)

    out_h = _health(pc_base, "an_out")
    passed &= check(out_h.get("packets_tx", 0) > 0,
                    "PC ArtNetOut sent packets",
                    f"packets_tx={out_h.get('packets_tx', 0)}")

    in_h = _health(esp_base, "an_in")
    passed &= check(in_h.get("packets_rx", 0) > 0,
                    "ESP32 ArtNetIn received packets",
                    f"packets_rx={in_h.get('packets_rx', 0)}")

    for mid in ("an_out", "an_tx_drv", "an_tx_sine", "an_tx_eff"):
        _rest(pc_base,  "DELETE", f"/api/modules/{mid}")
    for mid in ("an_in", "an_rx_eff"):
        _rest(esp_base, "DELETE", f"/api/modules/{mid}")

    log_path.parent.mkdir(parents=True, exist_ok=True)
    log_path.write_text("\n".join(lines) + f"\n{'PASS' if passed else 'FAIL'}: two-device Art-Net\n")
    return passed


# ---------------------------------------------------------------------------
# PC live test runner
# ---------------------------------------------------------------------------

def _run_live_pc() -> bool:
    """Start PC server, run live.py, optional cross-device test, stop server."""
    import shutil
    plat     = pc_platform()
    log_path = Path(f"deploy/live/live-pc-{plat}.log")
    out_path = Path(f"deploy/live/live-results-pc-{plat}.json")
    print(f"  ==> live test [PC / localhost] -> {log_path}", flush=True)

    exe = "projectMM.exe" if plat == "windows" else "projectMM"
    binary = Path(f"deploy/build/pc/{plat}/{exe}")
    if not binary.exists():
        print(f"  FAIL PC: {binary} not found — run deploy/build.py -target pc", flush=True)
        return False

    cwd_pc = Path(f"deploy/build/pc/{plat}")
    cwd_pc.mkdir(parents=True, exist_ok=True)
    (cwd_pc / "state").mkdir(exist_ok=True)
    Path("deploy/live").mkdir(parents=True, exist_ok=True)

    with open(log_path, "w") as logf:
        srv = subprocess.Popen(
            [str(binary.resolve()), "--count", "999999999"],
            stdout=logf, stderr=logf, cwd=str(cwd_pc),
        )
    time.sleep(2)

    ok = False
    try:
        ret = subprocess.run(
            [sys.executable, "deploy/live.py", "--host", "localhost",
             "--out", str(out_path)],
            env={**os.environ, "PYTHONUTF8": "1"},
        )

        # Clean up PC modules so UDP broadcasts don't interfere with cross-device test
        from deploy.live import Client
        _pc = Client("http://localhost:80")
        _pc.delete_all_modules()
        del _pc

        # Two-device Art-Net test: attempt while server is up if an ESP32 is reachable
        esp_ip = _find_reachable_esp32()
        if esp_ip:
            two_dev_log = Path("deploy/live/live-two-device-artnet.log")
            _run_two_device_artnet_test(esp_ip, two_dev_log)

        ok = ret.returncode == 0
    finally:
        srv.terminate()
        try:
            srv.wait(timeout=5)
        except subprocess.TimeoutExpired:
            srv.kill()

    last_good = out_path.with_name(out_path.stem + "-last-good.json")
    if ok:
        print("  PASS: live test [PC]", flush=True)
        with open(log_path, "a") as f:
            f.write("\nPASS: live test [PC]\n")
        shutil.copy2(out_path, last_good)
    else:
        print(f"  FAIL: live test [PC] (see {log_path})", flush=True)
        with open(log_path, "a") as f:
            f.write("\nFAIL: live test [PC]\n")
    return ok


def _find_reachable_esp32() -> str | None:
    """Return the IP of the first reachable test:true ESP32, or None."""
    for d in select({}, default_test_true=True):
        if d.get("type") != "esp32":
            continue
        ip = d.get("ip", "")
        if not ip:
            continue
        probe = _rest(f"http://{ip}:80", "GET", "/api/system")
        if not probe.get("error"):
            return ip
    return None


# ---------------------------------------------------------------------------
# Scenario baseline (non-fatal)
# ---------------------------------------------------------------------------

def _run_scenario_baseline():
    plat = pc_platform()
    exe = "projectMM.exe" if plat == "windows" else "projectMM"
    binary = Path(f"deploy/build/pc/{plat}/{exe}")
    if not binary.exists():
        print("  SKIP scenario baseline: binary not found", file=sys.stderr)
        return
    cwd = Path(f"deploy/build/pc/{plat}")
    srv = subprocess.Popen(
        [str(binary.resolve()), "--count", "999999999"],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        cwd=str(cwd),
    )
    try:
        time.sleep(2)
        ret = subprocess.run(
            ["uv", "run", "deploy/scenario.py", "--compare-baseline"],
            env={**os.environ, "PYTHONUTF8": "1"},
        )
        if ret.returncode != 0:
            print("  WARN: scenario baseline: regression(s) detected", file=sys.stderr)
        else:
            print("  OK: scenario baseline: no regressions", file=sys.stderr)
    finally:
        srv.terminate()
        try:
            srv.wait(timeout=5)
        except subprocess.TimeoutExpired:
            srv.kill()


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main():
    argparse.ArgumentParser(
        description="PC live tests: start server, run live.py, scenario baseline"
    ).parse_args()

    py = ["uv", "run"]
    passed = failed = 0

    STEPS = ["live pc", "scenario baseline", "summarise"]
    total = len(STEPS)
    counter = [0]

    print(f"==> live_pc.py: {total} steps: {' → '.join(STEPS)}", file=sys.stderr)

    def step(desc, cmd):
        nonlocal passed, failed
        counter[0] += 1
        print(f"\n[{counter[0]}/{total}] {desc}", file=sys.stderr)
        if run_step(desc, cmd):
            passed += 1
        else:
            failed += 1

    counter[0] += 1
    print(f"\n[{counter[0]}/{total}] live pc", file=sys.stderr)
    if _run_live_pc():
        passed += 1
    else:
        failed += 1

    counter[0] += 1
    print(f"\n[{counter[0]}/{total}] scenario baseline", file=sys.stderr)
    _run_scenario_baseline()

    step("summarise", py + ["deploy/summarise.py"])

    print(file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)
    print(f"  live_pc.py: {passed} passed, {failed} failed", file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)

    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
