#!/usr/bin/env python3
"""deploy/flash.py — flash pre-built firmware to matching ESP32 devices.

Usage: python3 deploy/flash.py [-<field> <value> ...] [--workers N] [--help]

Device selection (any field from devicelist.json):
  -mac <mac>               single device by MAC
  -ip  <ip>                single device by IP
  -port <path>             single device by serial port
  -env <env>               all test:true devices with this PlatformIO env
  -group <name>            all test:true devices in this group
  -device_name <name>      single device by name
  (no args)                all test:true ESP32 devices

Options:
  --workers N              parallel flash workers (default: 4)

Requires firmware built by deploy/build.py -target <env>.
Log: deploy/flash/flash-<env>-MM-<last4>.log per device
"""
import sys

sys.dont_write_bytecode = True

import argparse
import datetime
import json
import subprocess
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

sys.path.insert(0, ".")
from deploy._lib import parse_filters, pio_paths, select


def _write_flash_md(env: str, mac_id: str, name: str, log_path: str, ok: bool) -> None:
    now = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    status_icon = "✅" if ok else "❌"
    status = "PASS" if ok else "FAIL"
    lines = [
        f"# Flash — {name} ({env})",
        "",
        f"{status_icon} **{status}** — {now}",
        "",
        "| Field | Value |",
        "|-------|-------|",
        f"| Device | `{name}` |",
        f"| Environment | `{env}` |",
        f"| MAC | `{mac_id}` |",
        f"| Firmware | `deploy/build/esp32/{env}/projectMM-{env}.bin` |",
        f"| Log | `{log_path}` |",
        "",
    ]
    md = Path("docs/status") / f"flash-{env}-{mac_id}.md"
    md.parent.mkdir(parents=True, exist_ok=True)
    md.write_text("\n".join(lines), encoding="utf-8")


def filter_lines(output):
    """Remove 'Writing at' progress lines and collapse blank runs."""
    lines = [line for line in output.splitlines() if "Writing at " not in line]
    result = []
    for i, line in enumerate(lines):
        if line.strip() or (i == 0 or lines[i - 1].strip()):
            result.append(line)
    return "\n".join(result)


def _flash_one(d: dict, esptool: str) -> bool:
    """Flash firmware to a single device. Returns True on success."""
    env     = d.get("env", "")
    port    = d.get("port", "")
    mac_raw = d.get("mac", "").replace(":", "")
    mac_id  = "MM-" + mac_raw[-4:].upper() if mac_raw else "unknown"
    name    = d.get("device_name", mac_id)

    if not env:
        print(f"  SKIP {name}: no env in devicelist.json", flush=True)
        return True  # skip is not a failure
    if not port:
        print(f"  SKIP {name}: no port in devicelist.json", flush=True)
        return True

    build_dir = Path(f"deploy/build/esp32/{env}")
    fa_path   = build_dir / "flash_args.json"
    if not fa_path.exists():
        print(f"  FAIL {name}: {fa_path} not found — run deploy/build.py -target {env}", flush=True)
        return False

    fa         = json.loads(fa_path.read_text())
    chip       = fa.get("chip", "esp32")
    flash_mode = fa.get("flash_mode", "keep")
    flash_freq = fa.get("flash_freq", "keep")
    baud       = str(fa.get("baud", 460800))

    image_args = []
    for img in fa.get("images", []):
        bin_file = build_dir / img["file"]
        if not bin_file.exists():
            print(f"  FAIL {name}: {bin_file} not found — rebuild with deploy/build.py -target {env}", flush=True)
            return False
        image_args += [img["offset"], str(bin_file)]

    log_path = Path(f"deploy/flash/flash-{env}-{mac_id}.log")
    print(f"  ==> flash [{name} / {env} on {port}] -> {log_path}", flush=True)

    cmd = [esptool,
           "--chip", chip, "--port", port, "--baud", baud,
           "write-flash", "--flash-mode", flash_mode,
           "--flash-freq", flash_freq, "--flash-size", "detect",
           ] + image_args
    result = subprocess.run(cmd, capture_output=True)
    output = (result.stdout + result.stderr).decode(errors="replace")
    filtered = filter_lines(output)

    if result.returncode == 0:
        log_path.write_text(filtered + "\nPASS: flash\n")
        print(f"  PASS: flash [{name}]", flush=True)
        _write_flash_md(env, mac_id, name, str(log_path), True)
        return True
    else:
        log_path.write_text(filtered + "\nFAIL: flash\n")
        print(f"  FAIL: flash [{name}] (see {log_path})", flush=True)
        _write_flash_md(env, mac_id, name, str(log_path), False)
        return False


def main():
    p = argparse.ArgumentParser(description="Flash ESP32 devices", add_help=False)
    p.add_argument("--help", "-h", action="store_true")
    p.add_argument("--workers", "-w", type=int, default=4,
                   help="Parallel flash workers (default: 4)")
    p.add_argument("--connected", action="store_true",
                   help="Only flash devices whose serial port exists on disk.")
    args, rest = p.parse_known_args()
    if args.help:
        print(__doc__)
        return 0

    filters = parse_filters(rest)
    if "type" not in filters:
        filters["type"] = "esp32"
    devices = select(filters, default_test_true=not (set(filters) - {"type", "group"}),
                     connected_only=args.connected)

    if not devices:
        print("==> no matching ESP32 devices in devicelist.json", file=sys.stderr)
        return 0

    print(f"==> flash: {len(devices)} device(s) matched (workers={args.workers})", file=sys.stderr)
    Path("deploy/flash").mkdir(parents=True, exist_ok=True)

    esptool = str(pio_paths()["esptool"])
    pass_count = fail_count = 0

    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        futures = {pool.submit(_flash_one, d, esptool): d for d in devices}
        for future in as_completed(futures):
            if future.result():
                pass_count += 1
            else:
                fail_count += 1

    print(f"\n=== flash.py: {pass_count} passed, {fail_count} failed ===", flush=True)
    return 1 if fail_count > 0 else 0


if __name__ == "__main__":
    sys.exit(main())
