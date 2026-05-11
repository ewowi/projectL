#!/usr/bin/env python3
"""deploy/start_mkdocs.py — start mkdocs serve and stream its output.

Kills any existing mkdocs processes first, then starts a fresh one.
Run via the deploy UI or terminal; Ctrl+C / SIGTERM stops the server.

Usage: uv run deploy/start_mkdocs.py [--dev-addr 127.0.0.1:8000]
"""
import sys

sys.dont_write_bytecode = True

import signal
import subprocess

sys.path.insert(0, ".")
from deploy._lib import pc_platform


def main() -> int:
    addr = "127.0.0.1:8000"
    args = sys.argv[1:]
    if "--dev-addr" in args:
        idx = args.index("--dev-addr")
        if idx + 1 < len(args):
            addr = args[idx + 1]

    plat = pc_platform()
    if plat == "windows":
        subprocess.run(["taskkill", "/F", "/IM", "mkdocs.exe"], capture_output=True)
        subprocess.run(["taskkill", "/F", "/IM", "mkdocs"], capture_output=True)
    else:
        subprocess.run(["pkill", "-f", "mkdocs serve"], capture_output=True)

    print(f"==> Starting mkdocs serve on http://{addr}", flush=True)
    proc = subprocess.Popen(
        ["uv", "run", "mkdocs", "serve", "--dev-addr", addr],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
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
