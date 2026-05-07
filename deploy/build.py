#!/usr/bin/env python3
"""deploy/build.py — compile firmware for PC or an ESP32 environment.

Usage: python3 deploy/build.py -target <target> [--help]

  -target pc              cmake configure + build (does NOT run tests; use unittest.py)
  -target esp32dev        pio run --environment esp32dev
  -target esp32s3_n16r8   pio run --environment esp32s3_n16r8

Outputs:
  deploy/build/pc/{platform}/build.log
  docs/status/build-pc-{platform}.md       (pass/fail, binary size, warning count)
  deploy/build/esp32/<target>/build.log
  docs/status/build-esp32-{target}.md      (pass/fail, firmware size, warning count)

ESP32: uses PlatformIO's bundled Python — no system Python / fatfs conflicts.
"""
import sys

sys.dont_write_bytecode = True

import argparse
import configparser
import datetime
import glob
import json
import os
import re
import shutil
import subprocess
from pathlib import Path

sys.path.insert(0, ".")
from deploy._lib import pc_platform, pio_paths


def run_tee(cmd, log_path, append=False, env=None):
    mode = "a" if append else "w"
    with open(log_path, mode, encoding="utf-8") as f:
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env)
        for raw in proc.stdout:
            text = raw.decode(errors="replace")
            sys.stderr.write(text)
            sys.stderr.flush()
            f.write(text)
        proc.wait()
    return proc.returncode


def _write_build_md(log_path: str, rc: int, plat: str) -> None:
    now = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    icon = "✅" if rc == 0 else "❌"
    status = "PASS" if rc == 0 else "FAIL"

    warning_lines = []
    try:
        text = Path(log_path).read_text(encoding="utf-8", errors="replace")
        warning_lines = [ln.rstrip() for ln in text.splitlines() if re.search(r'\bwarning:', ln, re.IGNORECASE)]
    except OSError:
        pass
    warnings = len(warning_lines)

    exe = "projectMM.exe" if plat == "windows" else "projectMM"
    binary = Path(f"deploy/build/pc/{plat}/{exe}")
    size_str = "—"
    if binary.exists():
        b = binary.stat().st_size
        size_str = f"{b:,} B ({b // 1024:,} KB)"

    out = Path("docs/status")
    out.mkdir(parents=True, exist_ok=True)
    lines = [
        f"# Build — PC ({plat})",
        "",
        f"{icon} **{status}** — {now}",
        "",
        "| Field | Value |",
        "|-------|-------|",
        f"| Platform | `{plat}` |",
        f"| Binary | `deploy/build/pc/{plat}/{exe}` |",
        f"| Binary size | {size_str} |",
        f"| Warnings | {warnings} |",
        f"| Log | `{log_path}` |",
        "",
    ]
    if warning_lines:
        lines += ["## Warnings", "", "```"]
        lines += warning_lines
        lines += ["```", ""]
    md = out / f"build-pc-{plat}.md"
    md.write_text("\n".join(lines), encoding="utf-8")
    print(f"    wrote {md}", file=sys.stderr)


def build_pc(log):
    plat = pc_platform()
    build_dir = f"deploy/build/pc/{plat}"
    Path(build_dir).mkdir(parents=True, exist_ok=True)
    print(f"==> build PC -> {log}", file=sys.stderr)
    configure_cmd = ["cmake", "-B", build_dir, "-DCMAKE_BUILD_TYPE=Release"]
    # Ninja gives a single-config generator on Windows so the binary lands at
    # deploy/build/pc/{plat}/projectMM.exe, not in a Release/ subdirectory
    # produced by the default MSVC multi-config generator.
    if plat == "windows":
        configure_cmd += ["-G", "Ninja"]
    rc = run_tee(configure_cmd, log)
    if rc != 0:
        return rc
    rc = run_tee(["cmake", "--build", build_dir, "--config", "Release"], log, append=True)
    if rc == 0:
        with open(log, "a") as f:
            f.write("    PASS: build pc\n")
        print("    PASS: build pc", file=sys.stderr)
    _write_build_md(log, rc, plat)
    return rc


def _write_build_esp32_md(log_path: str, rc: int, target: str) -> None:
    now = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    status_icon = "✅" if rc == 0 else "❌"
    status = "PASS" if rc == 0 else "FAIL"

    warning_lines = []
    try:
        text = Path(log_path).read_text(encoding="utf-8", errors="replace")
        warning_lines = [ln.rstrip() for ln in text.splitlines() if re.search(r'\bwarning:', ln, re.IGNORECASE)]
    except OSError:
        pass
    warnings = len(warning_lines)

    fw_bin = Path(f"deploy/build/esp32/{target}/projectMM-{target}.bin")
    size_str = "—"
    if fw_bin.exists():
        b = fw_bin.stat().st_size
        size_str = f"{b:,} B ({b // 1024:,} KB)"

    out = Path("docs/status")
    out.mkdir(parents=True, exist_ok=True)
    lines = [
        f"# Build — ESP32 ({target})",
        "",
        f"{status_icon} **{status}** — {now}",
        "",
        "| Field | Value |",
        "|-------|-------|",
        f"| Environment | `{target}` |",
        f"| Firmware | `{fw_bin}` |",
        f"| Firmware size | {size_str} |",
        f"| Warnings | {warnings} |",
        f"| Log | `{log_path}` |",
        "",
    ]
    if warning_lines:
        lines += ["## Warnings", "", "```"]
        lines += warning_lines
        lines += ["```", ""]
    md = out / f"build-esp32-{target}.md"
    md.write_text("\n".join(lines), encoding="utf-8")
    print(f"    wrote {md}", file=sys.stderr)


def build_esp32(target, log, pio, env_path):
    Path(f"deploy/build/esp32/{target}").mkdir(parents=True, exist_ok=True)
    print(f"==> build esp32 [{target}] -> {log}", file=sys.stderr)
    proc_env = {**os.environ, "PATH": env_path}
    rc = run_tee([str(pio), "run", "--environment", target], log, env=proc_env)
    if rc != 0:
        _write_build_esp32_md(log, rc, target)
        return rc

    out_dir = Path(f"deploy/build/esp32/{target}")
    src = Path(f".pio/build/{target}")

    # Copy binary artifacts; firmware gets the release name (matches CI artifact).
    fw_name = f"projectMM-{target}.bin"
    for src_name, dst_name in [
        ("firmware.bin",    fw_name),
        ("bootloader.bin",  "bootloader.bin"),
        ("partitions.bin",  "partitions.bin"),
    ]:
        p = src / src_name
        if p.exists():
            shutil.copy2(p, out_dir / dst_name)

    # Copy boot_app0.bin from the Arduino framework.
    for p in glob.glob(os.path.expanduser(
            "~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin")):
        shutil.copy2(p, out_dir / "boot_app0.bin")
        break

    # Derive chip and flash params from platformio.ini + board JSON.
    cfg = configparser.ConfigParser()
    cfg.read("platformio.ini")
    board_name = cfg.get(f"env:{target}", "board", fallback="")

    board_json = {}
    for p in sorted(glob.glob(os.path.expanduser(
            f"~/.platformio/platforms/espressif32*/boards/{board_name}.json")), reverse=True):
        board_json = json.load(open(p))
        break

    mcu  = board_json.get("build", {}).get("mcu", "esp32")
    baud = board_json.get("upload", {}).get("speed", 460800)

    # Use "keep" so esptool preserves flash params baked into binary by toolchain —
    # overriding causes boot loops on qio_opi boards like esp32s3.
    if mcu in ("esp32", "esp32s2"):
        bl_offset = "0x1000"
    elif mcu in ("esp32p4", "esp32c5"):
        bl_offset = "0x2000"
    else:  # esp32s3, esp32c3, esp32c6, esp32h2, …
        bl_offset = "0x0000"

    flash_args = {
        "chip": mcu, "flash_mode": "keep", "flash_freq": "keep", "baud": baud,
        "images": [
            {"offset": bl_offset, "file": "bootloader.bin"},
            {"offset": "0x8000",  "file": "partitions.bin"},
            {"offset": "0xe000",  "file": "boot_app0.bin"},
            {"offset": "0x10000", "file": fw_name},
        ],
    }
    fa_path = out_dir / "flash_args.json"
    fa_path.write_text(json.dumps(flash_args, indent=2))
    print(f"    wrote {fa_path} (chip={mcu})")

    with open(log, "a") as f:
        f.write(f"    PASS: build esp32 [{target}]\n")
    print(f"    PASS: build esp32 [{target}]", file=sys.stderr)
    _write_build_esp32_md(log, 0, target)
    return 0


def main():
    p = argparse.ArgumentParser(description="Build PC or ESP32 firmware")
    p.add_argument("-target", required=True,
                   help="pc | esp32dev | esp32s3_n16r8 | ...")
    args = p.parse_args()
    target = args.target

    if target == "pc":
        plat = pc_platform()
        return build_pc(f"deploy/build/pc/{plat}/build.log")
    else:
        paths = pio_paths()
        if not paths["pio"].exists():
            print(f"ERROR: PlatformIO not found at {paths['pio']}", file=sys.stderr)
            return 1
        log = f"deploy/build/esp32/{target}/build.log"
        return build_esp32(target, log, paths["pio"], paths["env_path"])


if __name__ == "__main__":
    sys.exit(main())
