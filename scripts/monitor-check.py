#!/usr/bin/env python3
"""
monitor-check.py — assert projectMM boot milestones from serial output.

Usage:
  scripts/monitor-check.py --port <dev> [--timeout <sec>] [--http-host <ip>] [--help]

  --port  <dev>    Serial port to read (e.g. /dev/cu.usbmodem2021401)
  --timeout <sec>  Total seconds to wait for all milestones (default: 30)
  --http-host <ip> If given, also GET http://<ip>/api/modules and assert ≥1 module
  --help           Print this message and exit

Milestones checked (order-free, each with its own deadline):
  1. "projectMM hello"        within  2 s
  2. "Scheduler setup"        within  5 s
  3. "HTTP listening on :80"  within  5 s
  4. "WS listening on :81"    within  5 s
  5. ≥1 module in GET /api/modules (requires --http-host)  within  8 s

Exit codes:
  0  all milestones seen
  1  one or more milestones missing or timed out
"""

import argparse
import sys
import time
import threading

try:
    import serial
except ImportError:
    print("ERROR: pyserial not installed. Run: pip install pyserial", file=sys.stderr)
    sys.exit(1)


MILESTONES = [
    ("projectMM hello",       2.0),
    ("Scheduler setup",       5.0),
    ("HTTP listening on :80", 5.0),
    ("WS listening on :81",   5.0),
]


def parse_args():
    p = argparse.ArgumentParser(
        description="Assert projectMM boot milestones from serial output.",
        add_help=False,
    )
    p.add_argument("--port",      required=True)
    p.add_argument("--timeout",   type=float, default=30.0)
    p.add_argument("--http-host", default=None)
    p.add_argument("--help", "-h", action="store_true")
    args = p.parse_args()
    if args.help:
        print(__doc__)
        sys.exit(0)
    return args


def read_serial(port, timeout_s, lines_out, stop_event):
    """Read serial lines into lines_out until stop_event is set or timeout."""
    try:
        s = serial.Serial(port, 115200, timeout=0.5)
    except serial.SerialException as e:
        print(f"ERROR opening {port}: {e}", file=sys.stderr)
        stop_event.set()
        return

    deadline = time.time() + timeout_s
    while not stop_event.is_set() and time.time() < deadline:
        raw = s.readline()
        if not raw:
            continue
        try:
            line = raw.decode("utf-8", errors="replace").rstrip()
        except Exception:
            continue
        if not line:
            continue
        ratio = sum(1 for c in line if c.isprintable()) / len(line)
        if ratio < 0.7 or not line[0].isprintable():
            continue
        print(f"[serial] {line}", flush=True)
        lines_out.append((time.time(), line))
    s.close()


def check_milestones(lines, start_time, milestones):
    """Return list of (label, passed) for each milestone."""
    results = []
    for label, deadline_offset in milestones:
        deadline = start_time + deadline_offset
        found = any(
            label in line and ts <= deadline
            for ts, line in lines
        )
        results.append((label, found))
    return results


def check_http(host, deadline):
    """Return True if GET /api/modules returns ≥1 module before deadline."""
    import urllib.request
    import json as _json
    url = f"http://{host}/api/modules"
    while time.time() < deadline:
        try:
            with urllib.request.urlopen(url, timeout=2) as resp:
                data = _json.loads(resp.read())
                if isinstance(data, list) and len(data) >= 1:
                    return True
        except Exception:
            pass
        time.sleep(0.5)
    return False


def main():
    args = parse_args()

    lines = []
    stop  = threading.Event()
    start = time.time()

    reader = threading.Thread(
        target=read_serial,
        args=(args.port, args.timeout, lines, stop),
        daemon=True,
    )
    reader.start()

    # Wait for maximum milestone deadline + small margin.
    max_deadline = max(d for _, d in MILESTONES)
    time.sleep(min(max_deadline + 1.0, args.timeout))
    stop.set()
    reader.join(timeout=2.0)

    results = check_milestones(lines, start, MILESTONES)

    # HTTP module check.
    if args.http_host:
        http_passed = check_http(args.http_host, start + 8.0)
        results.append(("≥1 module in GET /api/modules", http_passed))

    # Print results.
    print("\n=== monitor-check results ===")
    all_pass = True
    for label, passed in results:
        status = "PASS" if passed else "FAIL"
        print(f"  [{status}] {label}")
        if not passed:
            all_pass = False

    if all_pass:
        print("\nAll milestones passed.")
        sys.exit(0)
    else:
        print("\nOne or more milestones FAILED.")
        sys.exit(1)


if __name__ == "__main__":
    main()
