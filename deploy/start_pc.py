#!/usr/bin/env python3
"""deploy/start_pc.py — start the projectMM PC server and stream its output.

Kills any existing projectMM instance first, then starts a fresh one.
Run via the deploy UI or terminal; Ctrl+C / SIGTERM stops the server.
"""
import sys

sys.dont_write_bytecode = True

import signal
import subprocess
from pathlib import Path

sys.path.insert(0, ".")
from deploy._lib import pc_platform


def main() -> int:
    plat = pc_platform()
    exe = "projectMM.exe" if plat == "windows" else "projectMM"
    binary = Path(f"deploy/build/pc/{plat}/{exe}")

    if not binary.exists():
        print(f"ERROR: {binary} not found — run 'Build' first.", flush=True)
        return 1

    binary_abs = binary.resolve()
    cwd_pc = Path(f"deploy/build/pc/{plat}")
    cwd_pc.mkdir(parents=True, exist_ok=True)
    (cwd_pc / "state").mkdir(exist_ok=True)

    if plat == "windows":
        subprocess.run(["taskkill", "/F", "/IM", "projectMM.exe"], capture_output=True)
    else:
        subprocess.run(["pkill", "-f", "projectMM"], capture_output=True)

    print(f"==> Starting PC server [{plat}]: {binary_abs}", flush=True)
    proc = subprocess.Popen(
        [str(binary_abs)],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        cwd=str(cwd_pc),
    )

    def _stop(sig, frame):
        proc.terminate()

    signal.signal(signal.SIGTERM, _stop)

    for line in proc.stdout:
        print(line, end="", flush=True)

    proc.wait()
    return proc.returncode


if __name__ == "__main__":
    sys.exit(main())
