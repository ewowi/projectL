#!/usr/bin/env python3
"""deploy/summarise.py — read per-step docs/status/*.md and generate docs/status/index.md.

Usage: python3 deploy/summarise.py [--help]

Reads md files written by each deploy step (build.py, flash.py, run.py, live.py,
unittest.py, codeanalysis.py) and produces:
  docs/status/index.md   — deploy table + test results + detail links

Output: docs/status/index.md
"""
import sys

sys.dont_write_bytecode = True

import argparse
import datetime
import os
import platform
import re
from pathlib import Path

sys.path.insert(0, ".")
from deploy._lib import load_devices

KNOWN_PC_PLATFORMS = ("windows", "macos", "linux")

_PLAT_MAP = {"darwin": "macos", "windows": "windows", "linux": "linux"}
CURRENT_PC_PLATFORM = _PLAT_MAP.get(platform.system().lower(), platform.system().lower())


def md_status(path):
    """Return True/False/None by reading ✅ **PASS** or ❌ **FAIL** from a step md."""
    if not os.path.exists(path):
        return None
    text = Path(path).read_text(encoding="utf-8", errors="replace")
    if re.search(r'✅\s+\*\*PASS\*\*', text):
        return True
    if re.search(r'❌\s+\*\*FAIL\*\*', text):
        return False
    return None


def md_live_status(path):
    """Return True/False/None by reading the test count line from a live-results md."""
    if not os.path.exists(path):
        return None
    text = Path(path).read_text(encoding="utf-8", errors="replace")
    m = re.search(r'\*\*(\d+) tests \| (\d+) passed \| (\d+) failed\*\*', text)
    if not m:
        return None
    return int(m.group(3)) == 0


def icon(status):
    if status is True:
        return "✅"
    if status is False:
        return "❌"
    return "—"


def _load_live_data(live_dir: Path, devices: list, status_dir: Path = None) -> list:
    """Return device_entries by scanning per-env md files written by live.py.

    PC: reads docs/status/live-results-pc-{platform}.md.
    ESP32: reads docs/status/live-results-{env}.md (live.py strips the MAC
    suffix before writing, so one md per env is the last-good result on disk).
    """
    if status_dir is None:
        status_dir = Path("docs/status")
    entries = []

    # PC: parse md written by live.py
    for plat in KNOWN_PC_PLATFORMS:
        md = status_dir / f"live-pc-{plat}.md"
        if not md.exists():
            continue
        try:
            text = md.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        m = re.search(r'\*\*(\d+) tests \| (\d+) passed \| (\d+) failed\*\*', text)
        if not m:
            continue
        _, n_pass, n_fail = int(m.group(1)), int(m.group(2)), int(m.group(3))
        results = [{"ok": True}] * n_pass + [{"ok": False}] * n_fail
        # Parse fps and heap from last scenario step row: | scenario | step | fps | heap |
        rows = re.findall(r'\|\s*[\w.-]+\s*\|\s*[\w.-]+\s*\|\s*(\d+)\s*\|\s*([\d.]+)\s*\|', text)
        fps  = int(rows[-1][0])         if rows else None
        heap = float(rows[-1][1])       if rows else None
        vm   = re.search(r'version\s+([\d.]+)', text)
        entries.append({
            "label": f"PC ({plat})", "current": True,
            "type": "pc", "env": f"pc-{plat}",
            "results": results,
            "device": {
                "heap_free_kb": heap, "fps": fps,
                "firmware_version": vm.group(1) if vm else "",
            },
        })

    # ESP32: label lookup by env from devicelist.json
    dev_label: dict = {}
    for d in devices:
        if d.get("type", "esp32") == "pc":
            continue
        env = d.get("env", "")
        if env:
            dev_label[env] = d.get("device_name", env)

    # Scan docs/status/live-{env}.md (one per env; MAC stripped by live.py)
    for md in sorted(status_dir.glob("live-*.md")):
        env = md.stem[len("live-"):]
        if not env or env.startswith("pc-"):
            continue
        try:
            text = md.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        m = re.search(r'\*\*(\d+) tests \| (\d+) passed \| (\d+) failed\*\*', text)
        if not m:
            continue
        _, n_pass, n_fail = int(m.group(1)), int(m.group(2)), int(m.group(3))
        results = [{"ok": True}] * n_pass + [{"ok": False}] * n_fail
        rows = re.findall(r'\|\s*[\w.-]+\s*\|\s*[\w.-]+\s*\|\s*(\d+)\s*\|\s*([\d.]+)\s*\|', text)
        fps  = int(rows[-1][0])   if rows else None
        heap = float(rows[-1][1]) if rows else None
        vm   = re.search(r'version\s+([\d.]+)', text)
        entries.append({
            "label": dev_label.get(env, env), "current": True,
            "type": "esp32", "env": env,
            "results": results,
            "device": {
                "heap_free_kb": heap, "fps": fps,
                "firmware_version": vm.group(1) if vm else "",
            },
        })

    return entries


def _write_index_md(out: Path, now: str,
                    device_entries: list, live_files: dict,
                    devices: list = None) -> None:
    """Write docs/status/index.md — deploy table, test results, and detail links."""
    ut_total = ut_passed = ut_failed = 0
    test_md = "docs/status/test-results.md"
    if os.path.exists(test_md):
        m = re.search(
            r'\*\*(\d+) total \| (\d+) passed \| (\d+) failed\*\*',
            Path(test_md).read_text(encoding="utf-8", errors="replace"),
        )
        if m:
            ut_total, ut_passed, ut_failed = int(m.group(1)), int(m.group(2)), int(m.group(3))
    ut_cell = (f"{'✅' if ut_failed == 0 else '❌'} {ut_passed}/{ut_total}"
               if ut_total else "—")

    lines = [f"# Overview — {now}", ""]

    # -- Deploy summary section --
    lines += ["## Deploy summary", "",
              "| Device | Type | Build | Flash | Run | Live | Last tested |",
              "|--------|------|-------|-------|-----|------|-------------|"]

    for plat in KNOWN_PC_PLATFORMS:
        md_paths = [
            f"docs/status/build-pc-{plat}.md",
            f"docs/status/run-pc-{plat}.md",
            f"docs/status/live-pc-{plat}.md",
        ]
        if not any(os.path.exists(p) for p in md_paths):
            continue
        build = md_status(md_paths[0])
        run   = md_status(md_paths[1])
        live  = md_live_status(md_paths[2])
        date  = _last_tested(*md_paths)
        lines.append(
            f"| PC ({plat}) | pc | {icon(build)} | {icon(None)} | {icon(run)} | {icon(live)} | {date} |"
        )

    if devices:
        for d in [d for d in devices if d.get("test") and d.get("type", "esp32") != "pc"]:
            dtype       = d.get("type", "esp32")
            env         = d.get("env", "")
            mac_raw     = d.get("mac", "").replace(":", "")
            mac_id      = "MM-" + mac_raw[-4:].upper() if mac_raw else "unknown"
            device_name = d.get("device_name", env)
            md_paths = [
                f"docs/status/build-esp32-{env}.md",
                f"docs/status/flash-{env}-{mac_id}.md",
                f"docs/status/run-{env}-{mac_id}.md",
                f"docs/status/live-{env}.md",
            ]
            if not any(os.path.exists(p) for p in md_paths):
                continue
            build = md_status(md_paths[0])
            flash = md_status(md_paths[1])
            run   = md_status(md_paths[2])
            live  = md_live_status(md_paths[3])
            date  = _last_tested(*md_paths)
            lines.append(
                f"| {device_name} | {dtype} | {icon(build)} | {icon(flash)} | {icon(run)} | {icon(live)} | {date} |"
            )

    lines += [""]

    # -- Test results section --
    lines += ["## Test results", "",
              "| Device | Type | Unit Tests | Live Tests | Mem Free (KB) | FPS |",
              "|--------|------|-----------|-----------|---------------|-----|"]

    seen_envs: set = set()
    for entry in device_entries:
        label   = entry["label"]
        dtype   = entry["type"]
        env     = entry["env"]
        results = entry.get("results", [])
        n_pass  = sum(1 for r in results if r.get("ok"))
        n_total = len(results)
        current = entry.get("current", True)
        dev     = entry.get("device", {})

        if n_total > 0:
            lt_icon = "✅" if (current and n_pass == n_total) else "❌"
            lt_text = f"{lt_icon} {n_pass}/{n_total}"
            if not current:
                lt_text += " \\*"
            live_path = live_files.get(env)
            lt_cell = (f"[{lt_text}]({live_path.name})" if live_path else lt_text)
        else:
            lt_cell = "—"

        heap = dev.get("heap_free_kb")
        fps  = dev.get("fps")
        heap_cell = f"{heap:.0f}" if heap is not None else "—"
        fps_cell  = f"{fps:,}"   if fps  is not None else "—"

        lines.append(
            f"| {label} | {dtype} | {ut_cell} | {lt_cell} | {heap_cell} | {fps_cell} |"
        )
        seen_envs.add(env)

    # Stub rows for devices with no live data.
    if devices:
        for plat in KNOWN_PC_PLATFORMS:
            env = f"pc-{plat}"
            if env in seen_envs:
                continue
            if any(os.path.exists(p) for p in [
                f"docs/status/build-pc-{plat}.md",
                f"docs/status/run-pc-{plat}.md",
                f"docs/status/live-pc-{plat}.md",
            ]):
                lines.append(f"| PC ({plat}) | pc | {ut_cell} | — | — | — |")
        for d in [d for d in devices if d.get("test") and d.get("type", "esp32") != "pc"]:
            env = d.get("env", "")
            if env in seen_envs:
                continue
            label = d.get("device_name", env)
            dtype = d.get("type", "esp32")
            lines.append(f"| {label} | {dtype} | {ut_cell} | — | — | — |")

    lines += ["", "> \\* stale — result from last-good run", ""]

    # -- Detail pages section --
    lines += ["## Detail pages", ""]
    lines += ["- [test-results.md](test-results.md) — full unit test breakdown by test file and complexity level"]
    # Build a label lookup from device_entries for nicer display names.
    env_label: dict = {e["env"]: e["label"] for e in device_entries}
    for env, path in sorted(live_files.items()):
        label = env_label.get(env) or env
        lines += [f"- [{path.name}]({path.name}) — live test run against {label}"]

    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"    wrote {out}")


def _last_tested(*paths: str) -> str:
    """Return the most recent mtime of existing log files as YYYY-MM-DD, or '—'."""
    mtimes = []
    for p in paths:
        try:
            mtimes.append(os.path.getmtime(p))
        except OSError:
            pass
    if not mtimes:
        return "—"
    return datetime.datetime.fromtimestamp(max(mtimes)).strftime("%Y-%m-%d %H:%M")




def _scan_live_files(status_dir: Path) -> dict:
    """Return {env: Path} for all existing live-{env}.md files on disk.

    Per-env MD files are written by live.py (which includes the ## Scenarios
    section with per-step fps/heap). summarise.py reads them for links only and
    must not overwrite them.
    """
    result: dict = {}
    for p in sorted(status_dir.glob("live-*.md")):
        env = p.stem[len("live-"):]
        if env:   # skip live.md itself (stem "live" → env "")
            result[env] = p
    return result


def main():
    argparse.ArgumentParser(description="Generate docs/status/*.md").parse_args()

    print("==> generating docs/status/*.md", file=sys.stderr)

    devices  = load_devices()
    now      = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    live_dir = Path("deploy/live")
    status_dir = Path("docs/status")

    device_entries = _load_live_data(live_dir, devices, status_dir)

    status_dir.mkdir(parents=True, exist_ok=True)

    live_files = _scan_live_files(status_dir)

    _write_index_md(
        status_dir / "index.md", now, device_entries, live_files, devices
    )

    print("    PASS: summarise.py", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
