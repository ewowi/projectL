#!/usr/bin/env python3
"""deploy/all_pc.py — PC inner loop: build + unit tests + PC live tests.

Usage: uv run deploy/all_pc.py [--help]

Runs the PC pipeline without touching hardware:
  1. deploy/build.py -target pc
  2. deploy/unittest.py
  3. deploy/livetest.py -type pc
  4. deploy/scenario.py --compare-baseline  (warning-only, non-fatal)
  5. deploy/summarise.py

Completes in under 60 s on a warm build. Used in CI and for local
development iteration without hardware attached.

Logs:
  deploy/build/pc/{platform}/build.log
  deploy/test/run-tests.log
  deploy/live/live-pc-{platform}.log
"""
import os
import subprocess
import sys
import time
from pathlib import Path

sys.dont_write_bytecode = True

import argparse

sys.path.insert(0, ".")
from deploy._lib import pc_platform, run_step


def _run_scenario_baseline():
    """Start the PC server, run scenario --compare-baseline, then stop it.
    Non-fatal: regressions print a warning but do not increment failed count."""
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


def main():
    argparse.ArgumentParser(
        description="PC inner loop: build + unit tests + PC live tests"
    ).parse_args()

    py = ["uv", "run"]
    passed = failed = 0

    def step(desc, cmd):
        nonlocal passed, failed
        if run_step(desc, cmd):
            passed += 1
        else:
            failed += 1

    step("build pc", py + ["deploy/build.py", "-target", "pc"])
    step("unittest", py + ["deploy/unittest.py"])
    step("livetest pc", py + ["deploy/livetest.py", "-type", "pc"])
    _run_scenario_baseline()
    step("summarise", py + ["deploy/summarise.py"])

    print(file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)
    print(f"  all_pc.py: {passed} passed, {failed} failed", file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)

    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
