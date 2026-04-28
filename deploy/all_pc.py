#!/usr/bin/env python3
"""deploy/all_pc.py — PC inner loop: build + unit tests + PC live tests.

Usage: uv run deploy/all_pc.py [--help]

Runs the PC pipeline without touching hardware:
  1. deploy/build.py -target pc
  2. deploy/unittest.py
  3. deploy/livetest.py -type pc
  4. deploy/summarise.py

Completes in under 60 s on a warm build. Used in CI and for local
development iteration without hardware attached.

Logs:
  deploy/build/pc/{platform}/build.log
  deploy/test/run-tests.log
  deploy/live/live-pc-{platform}.log
"""
import sys

sys.dont_write_bytecode = True

import argparse

sys.path.insert(0, ".")
from deploy._lib import run_step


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
    step("summarise", py + ["deploy/summarise.py"])

    print(file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)
    print(f"  all_pc.py: {passed} passed, {failed} failed", file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)

    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
