#!/usr/bin/env python3
"""Shared device selection library for deploy scripts.

Usage (from shell):
  python3 deploy/_lib.py select [-<field> <value> ...]   # filtered devices as JSON array
  python3 deploy/_lib.py list                            # all devices, one JSON object per line

Device selection: any field in devicelist.json can be used as a filter.
Multiple filters AND together. If no filters given, defaults to test:true devices.

Examples:
  python3 deploy/_lib.py select                          # all test:true
  python3 deploy/_lib.py select -type esp32              # all test:true ESP32
  python3 deploy/_lib.py select -group default           # all test:true in group "default"
  python3 deploy/_lib.py select -mac 24:DC:C3:A0:C1:BC  # exact MAC
  python3 deploy/_lib.py select -env esp32dev            # all test:true with this env
  python3 deploy/_lib.py select -ip 192.168.1.234
"""
import json
import os
import sys
from pathlib import Path

DEVICELIST = "deploy/devicelist.json"


def pc_platform() -> str:
    """Return 'windows', 'macos', or 'linux' for the current host."""
    import platform as _pf
    s = _pf.system()
    if s == "Windows":
        return "windows"
    if s == "Darwin":
        return "macos"
    return "linux"


def pio_paths():
    """Return platform-correct paths for PlatformIO binaries and an augmented PATH string."""
    home = Path.home()
    win = sys.platform == "win32"
    bin_dir = home / ".platformio" / "penv" / ("Scripts" if win else "bin")
    ext = ".exe" if win else ""
    paths = {
        "pio":     bin_dir / f"pio{ext}",
        "python":  bin_dir / f"python{ext}",
        "esptool": bin_dir / f"esptool{ext}",
    }
    if win:
        extra = [str(bin_dir)]
    else:
        extra = [
            str(home / ".platformio" / "python3" / "bin"),
            str(bin_dir),
        ]
    paths["env_path"] = os.pathsep.join(extra + [os.environ.get("PATH", "")])
    return paths


def load_devices():
    if os.path.exists(DEVICELIST):
        with open(DEVICELIST) as f:
            return json.load(f)
    return []


def save_devices(devices):
    with open(DEVICELIST, "w") as f:
        json.dump(devices, f, indent=2)


def parse_filters(args):
    """Parse -<field> <value> pairs from a list of strings."""
    filters = {}
    i = 0
    while i < len(args):
        arg = args[i]
        if arg.startswith("-") and not arg.startswith("--") and i + 1 < len(args):
            field = arg[1:]
            filters[field] = args[i + 1]
            i += 2
        else:
            i += 1
    return filters


def _coerce(value):
    """Normalise booleans for comparison."""
    if isinstance(value, bool):
        return "true" if value else "false"
    return str(value)


def match_device(device, filters):
    """Return True if device matches all filters."""
    for field, value in filters.items():
        if _coerce(device.get(field, "")) != _coerce(value):
            return False
    return True


def select(filters=None, default_test_true=True, connected_only=False):
    """Return devices matching filters.

    default_test_true and filters are independent: both conditions must pass.
    When default_test_true is True only test:true devices are included.
    When filters is non-empty every filter key must match.
    When connected_only is True only devices whose port exists on disk are included.

    This means select({"group": "prod"}, default_test_true=True) returns
    test:true devices in group prod — the expected farm-run behaviour.
    """
    filters = filters or {}
    devices = load_devices()
    result = []
    for d in devices:
        if default_test_true and not d.get("test", False):
            continue
        if filters and not match_device(d, filters):
            continue
        if connected_only and not os.path.exists(d.get("port", "")):
            continue
        result.append(d)
    return result


def upsert_device(new_entry, key_fields=("port", "mac")):
    """Insert or update a device in devicelist.json, matched by key_fields."""
    devices = load_devices()
    for i, d in enumerate(devices):
        for kf in key_fields:
            if kf in new_entry and kf in d and new_entry[kf] == d[kf]:
                # Merge: preserve manual fields, update discovered fields.
                merged = {**new_entry, **{k: v for k, v in d.items()
                                          if k in ("test", "device_name", "ip", "env")}}
                devices[i] = merged
                save_devices(devices)
                return
    devices.append(new_entry)
    save_devices(devices)


def run_step(desc, cmd):
    """Run a subprocess step with a banner; return True on success."""
    import subprocess
    print(file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)
    print(f"  {desc}", file=sys.stderr)
    print("══════════════════════════════════════════════", file=sys.stderr)
    result = subprocess.run(cmd)
    if result.returncode == 0:
        print(f"  => PASS: {desc}", file=sys.stderr)
        return True
    print(f"  => FAIL: {desc} (exit {result.returncode})", file=sys.stderr)
    return False


def wait_for_esp32s(timeout=60, interval=3, connected_only=False):
    """Poll /api/system on all test:true ESP32 devices until they respond."""
    import time
    from urllib.request import urlopen

    devs = [d for d in select({}, default_test_true=True, connected_only=connected_only)
            if d.get("type") == "esp32" and d.get("ip")]
    if not devs:
        return
    print("==> waiting for ESP32 devices to boot...", file=sys.stderr)
    deadline = time.time() + timeout
    pending = {d["ip"]: d.get("device_name", d["ip"]) for d in devs}
    while pending and time.time() < deadline:
        for ip in list(pending):
            try:
                urlopen(f"http://{ip}:80/api/system", timeout=2)
                print(f"  online: {pending.pop(ip)} ({ip})", flush=True)
            except Exception:
                pass
        if pending:
            time.sleep(interval)
    for ip, name in pending.items():
        print(f"  TIMEOUT: {name} ({ip}) did not respond within {timeout}s", flush=True)


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "select"
    filters = parse_filters(sys.argv[2:])

    if cmd == "select":
        # Default: test:true; with any filter: match exactly (no test:true default).
        result = select(filters, default_test_true=not filters)
        print(json.dumps(result, indent=2))
    elif cmd == "list":
        for d in load_devices():
            print(json.dumps(d))
    else:
        print(f"Unknown command: {cmd}", file=sys.stderr)
        sys.exit(1)
