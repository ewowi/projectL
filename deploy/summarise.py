#!/usr/bin/env python3
"""deploy/summarise.py — parse deploy log files and generate docs/status/*.md.

Usage: python3 deploy/summarise.py [--help]

Reads logs under deploy/{build,test,flash,live,run}/ and produces:
  docs/status/index.md                  — deploy table + test results + detail links
  docs/status/live-results-{env}.md     — per-env live test matrix (one file per env)

Output: docs/status/index.md,
        docs/status/live-results-{env}.md (one per env: pc-windows, pc-macos, esp32dev, ...)
"""
import sys

sys.dont_write_bytecode = True

import argparse
import datetime
import json
import os
import platform
import re
from pathlib import Path

sys.path.insert(0, ".")
from deploy._lib import load_devices

KNOWN_PC_PLATFORMS = ("windows", "macos", "linux")

_PLAT_MAP = {"darwin": "macos", "windows": "windows", "linux": "linux"}
CURRENT_PC_PLATFORM = _PLAT_MAP.get(platform.system().lower(), platform.system().lower())


def log_status(path):
    """Return True/False/None = pass/fail/not-run by scanning a log file."""
    if not os.path.exists(path):
        return None
    text = open(path).read()
    if re.search(r'\bPASS\b', text):
        return True
    if re.search(r'\bFAIL\b|ERROR|error:', text, re.IGNORECASE):
        return False
    if re.search(r'succeeded|Status: SUCCESS', text):
        return True
    if re.search(r'failed|Error', text):
        return False
    return None


def icon(status):
    if status is True:
        return "✅"
    if status is False:
        return "❌"
    return "—"


def _load_live_data(live_dir: Path, devices: list) -> list:
    """Return device_entries by scanning per-device JSON files directly.

    PC: scans for live-results-pc-{platform}.json per KNOWN_PC_PLATFORMS.
    ESP32: scans live_dir for live-results-{env}-{mac_id}.json files, using
    devicelist.json for human-readable labels where available.
    """
    entries = []

    # PC: one entry per detected platform
    for plat in KNOWN_PC_PLATFORMS:
        cur  = live_dir / f"live-results-pc-{plat}.json"
        last = live_dir / f"live-results-pc-{plat}-last-good.json"
        label = f"PC ({plat})"
        for path, current in [(cur, True), (last, False)]:
            if path.exists():
                try:
                    r = json.load(open(path))
                    entries.append({"label": label, "current": current,
                                    "type": "pc", "env": f"pc-{plat}", **r})
                    break
                except Exception:
                    pass

    # ESP32: build label lookup from devicelist.json, then scan filesystem
    dev_label: dict = {}
    for d in devices:
        if d.get("type", "esp32") == "pc":
            continue
        env     = d.get("env", "")
        mac_raw = d.get("mac", "").replace(":", "")
        mac_id  = "MM-" + mac_raw[-4:].upper() if mac_raw else ""
        if env and mac_id:
            dev_label[(env, mac_id)] = d.get("device_name", env)

    def _parse_esp32_key(name: str):
        """Return (env, mac_id) from a live-results-{env}-MM-{id}[...].json stem."""
        stem = name[len("live-results-"):]
        mm_idx = stem.rfind("-MM-")
        if mm_idx < 0:
            return None, None
        env    = stem[:mm_idx]
        mac_id = "MM-" + stem[mm_idx + 4:].split("-")[0]
        return env, mac_id

    seen: set = set()
    # Primary scan: current JSON files
    for cur in sorted(live_dir.glob("live-results-*-MM-*.json")):
        if "last-good" in cur.name:
            continue
        env, mac_id = _parse_esp32_key(cur.stem)
        if not env:
            continue
        key = (env, mac_id)
        if key in seen:
            continue
        seen.add(key)
        label = dev_label.get(key, f"{env}-{mac_id}")
        last  = cur.with_name(f"live-results-{env}-{mac_id}-last-good.json")
        for path, current in [(cur, True), (last, False)]:
            if path.exists():
                try:
                    r = json.load(open(path))
                    entries.append({"label": label, "current": current,
                                    "type": "esp32", "env": env, **r})
                    break
                except Exception:
                    pass

    # Fallback scan: last-good files whose primary was deleted (failed test)
    for lg in sorted(live_dir.glob("live-results-*-MM-*-last-good.json")):
        env, mac_id = _parse_esp32_key(lg.stem.replace("-last-good", ""))
        if not env:
            continue
        key = (env, mac_id)
        if key in seen:
            continue
        seen.add(key)
        label = dev_label.get(key, f"{env}-{mac_id}")
        try:
            r = json.load(open(lg))
            entries.append({"label": label, "current": False,
                            "type": "esp32", "env": env, **r})
        except Exception:
            pass

    return entries


def _write_index_md(out: Path, now: str, test_json: str,
                    device_entries: list, live_files: dict,
                    devices: list = None) -> None:
    """Write docs/status/index.md — deploy table, test results, and detail links."""
    ut_total = ut_passed = ut_failed = 0
    if os.path.exists(test_json):
        d = json.load(open(test_json))
        ut_total  = d.get("total", 0)
        ut_passed = d.get("passed", 0)
        ut_failed = d.get("failed", 0)
    ut_cell = (f"{'✅' if ut_failed == 0 else '❌'} {ut_passed}/{ut_total}"
               if ut_total else "—")

    lines = [f"# Status — {now}", ""]

    # -- Deploy summary section --
    lines += ["## Deploy summary", "",
              "| Device | Type | Build | Flash | Run | Live | Last tested |",
              "|--------|------|-------|-------|-----|------|-------------|"]

    for plat in KNOWN_PC_PLATFORMS:
        log_paths = [
            f"deploy/build/pc/{plat}/build.log",
            f"deploy/run/run-pc-{plat}.log",
            f"deploy/live/live-pc-{plat}.log",
        ]
        if not any(os.path.exists(p) for p in log_paths):
            continue
        build = log_status(log_paths[0])
        run   = log_status(log_paths[1])
        live  = log_status(log_paths[2])
        date  = _last_tested(*log_paths)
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
            log_paths = [
                f"deploy/build/esp32/{env}/build.log",
                f"deploy/flash/flash-{env}-{mac_id}.log",
                f"deploy/run/run-{env}-{mac_id}.log",
                f"deploy/live/live-{env}-{mac_id}.log",
            ]
            if not any(os.path.exists(p) for p in log_paths):
                continue
            build = log_status(log_paths[0])
            flash = log_status(log_paths[1])
            run   = log_status(log_paths[2])
            live  = log_status(log_paths[3])
            date  = _last_tested(*log_paths)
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
                f"deploy/build/pc/{plat}/build.log",
                f"deploy/run/run-pc-{plat}.log",
                f"deploy/live/live-pc-{plat}.log",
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
    lines += ["- [live-results.md](live-results.md) — live test index: links to per-platform results"]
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
    """Return {env: Path} for all existing live-results-{env}.md files on disk.

    Per-env MD files are written by live_suite.py (which includes the ## Scenarios
    section with per-step fps/heap). summarise.py reads them for links only and
    must not overwrite them.
    """
    result: dict = {}
    for p in sorted(status_dir.glob("live-results-*.md")):
        env = p.stem[len("live-results-"):]
        result[env] = p
    return result


def main():
    argparse.ArgumentParser(description="Generate docs/status/*.md").parse_args()

    print("==> generating docs/status/*.md", file=sys.stderr)

    devices  = load_devices()
    now      = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    live_dir = Path("deploy/live")
    test_json = "deploy/test/test-results.json"
    status_dir = Path("docs/status")

    device_entries = _load_live_data(live_dir, devices)

    status_dir.mkdir(parents=True, exist_ok=True)

    live_files = _scan_live_files(status_dir)

    _write_index_md(
        status_dir / "index.md", now, test_json, device_entries, live_files, devices
    )

    print("    PASS: summarise.py", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
