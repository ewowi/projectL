#!/usr/bin/env python3
"""deploy/buildToRun_pc.py — fast PC cycle: build + code analysis + unit tests + run.

Usage: uv run deploy/buildToRun_pc.py [--help]

Steps (no live tests — completes in under 30 s on a warm build):
  1. deploy/build.py -target pc
  2. deploy/codeanalysis.py
  3. deploy/unittest.py
  4. deploy/run.py -type pc
  5. deploy/summarise.py

Use this during development for a quick build-and-verify loop.
Run live_pc.py for live tests and scenario baseline, or all.py for the full pipeline.
"""
import sys

sys.dont_write_bytecode = True

import argparse

sys.path.insert(0, ".")
from deploy._lib import run_step


def main():
    argparse.ArgumentParser(
        description="Fast PC cycle: build + code analysis + unit tests + run"
    ).parse_args()

    py = ["uv", "run"]
    passed = failed = 0

    STEPS = ["build pc", "codeanalysis", "unittest", "run pc", "summarise"]
    total = len(STEPS)
    counter = [0]

    print(f"==> buildToRun_pc.py: {total} steps: {' → '.join(STEPS)}", file=sys.stderr)

    def step(desc, cmd):
        nonlocal passed, failed
        counter[0] += 1
        print(f"\n[{counter[0]}/{total}] {desc}", file=sys.stderr)
        if run_step(desc, cmd):
            passed += 1
        else:
            failed += 1

    step("build pc",     py + ["deploy/build.py", "-target", "pc"])
    step("codeanalysis", py + ["deploy/codeanalysis.py"])
    step("unittest",     py + ["deploy/unittest.py"])
    step("run pc",       py + ["deploy/run.py", "-type", "pc"])
    step("summarise",    py + ["deploy/summarise.py"])

    print(file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)
    print(f"  buildToRun_pc.py: {passed} passed, {failed} failed", file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)

    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
