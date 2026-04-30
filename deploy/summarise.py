#!/usr/bin/env python3
"""deploy/summarise.py — parse deploy log files and generate docs/status/*.md.

Usage: python3 deploy/summarise.py [--help]

Reads logs under deploy/{build,test,flash,live,run}/ and produces:
  docs/status/index.md                  — cross-device status hub
  docs/status/deploy-summary.md         — build/flash/run/live pipeline table
  docs/status/live-results-{env}.md     — per-env live test matrix (one file per env)

Output: docs/status/index.md, docs/status/deploy-summary.md,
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
    """Write docs/status/index.md — one row per device entry."""
    ut_total = ut_passed = ut_failed = 0
    if os.path.exists(test_json):
        d = json.load(open(test_json))
        ut_total  = d.get("total", 0)
        ut_passed = d.get("passed", 0)
        ut_failed = d.get("failed", 0)
    ut_cell = (f"{'✅' if ut_failed == 0 else '❌'} {ut_passed}/{ut_total}"
               if ut_total else "—")

    lines = [f"# Status — {now}", "",
             "| Device | Type | Unit Tests | Live Tests | Mem Free (KB) | FPS |",
             "|--------|------|-----------|-----------|---------------|-----|"]

    # Track which envs are already covered by live-data entries.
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

    # Add stub rows for devices with no live data (failed test deleted JSON).
    if devices:
        # PC platforms that have run logs but no live entry yet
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
        # ESP32 devices in devicelist without live entries
        for d in [d for d in devices if d.get("test") and d.get("type", "esp32") != "pc"]:
            env = d.get("env", "")
            if env in seen_envs:
                continue
            label = d.get("device_name", env)
            dtype = d.get("type", "esp32")
            lines.append(f"| {label} | {dtype} | {ut_cell} | — | — | — |")

    live_links = " — ".join(
        f"[Live tests ({env})]({p.name})"
        for env, p in sorted(live_files.items())
    )
    lines += ["",
              "> \\* stale — result from last-good run", "",
              "[Deploy pipeline](deploy-summary.md) —"
              " [Unit tests](test-results.md)" +
              (f" — {live_links}" if live_links else "")]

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


def _write_deploy_summary_md(out: Path, now: str, devices: list) -> None:
    """Write docs/status/deploy-summary.md — pipeline table; one PC row per platform."""
    lines = [f"# Deploy Summary — {now}", "",
             "| Device | Type | Build | Flash | Run | Live | Last tested |",
             "|--------|------|-------|-------|-----|------|-------------|"]

    # PC rows: one per platform that has any log (build, run, or live)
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

    # ESP32 rows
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

    lines += ["",
              "See [Status index](index.md) for unit tests, live tests, and performance."]

    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"    wrote {out}")


def _short_chip(model: str) -> str:
    """Shorten chip model string: 'ESP32-S3 Rev 2' -> 'ESP32-S3'."""
    return re.split(r'\s+[Rr]ev', model.strip())[0].strip()


def _write_single_env_results(out: Path, now: str, device_entries: list) -> None:
    """Write live-results-{env}.md for a single env group."""
    # Collect ordered test names
    test_order: list = []
    test_descs: dict = {}
    test_levels: dict = {}
    for entry in device_entries:
        for t in entry.get("results", []):
            name = t.get("name", "?")
            if name not in test_descs:
                test_order.append(name)
                test_descs[name] = t.get("description", "")
            if name not in test_levels and t.get("level"):
                test_levels[name] = t["level"]

    # Build result lookup
    results_map: dict = {name: {} for name in test_order}
    stale_labels: set = set()
    stale_ts: dict = {}
    for entry in device_entries:
        label   = entry["label"]
        current = entry.get("current", True)
        ts      = entry.get("timestamp", "")
        if not current:
            stale_labels.add(label)
            stale_ts[label] = ts
        for t in entry.get("results", []):
            name = t.get("name", "?")
            if name in results_map:
                results_map[name][label] = (current, bool(t.get("ok")))

    all_labels  = [e["label"] for e in device_entries]
    total_tests = len(test_order)
    n_all_pass  = sum(
        1 for name in test_order
        if all(results_map[name].get(lbl, (False, False))[1] for lbl in all_labels)
    )
    overall_icon = "✅" if n_all_pass == total_tests and total_tests > 0 else "❌"

    lines = [f"# Live Test Results — {now}", "",
             f"{overall_icon} **{n_all_pass}/{total_tests} tests pass on all devices**", ""]

    for label in sorted(stale_labels):
        lines.append(f"> \\* {label} — result from last-good run ({stale_ts.get(label, '')})")
    if stale_labels:
        lines.append("")

    # Column headers
    col_headers = []
    for e in device_entries:
        lbl  = e["label"]
        dtype = e.get("type", "esp32")
        chip = _short_chip(e.get("device", {}).get("chip_model", "")) if dtype != "pc" else ""
        col  = f"{lbl} ({chip})" if chip else lbl
        if lbl in stale_labels:
            col += " \\*"
        col_headers.append(col)

    header_cols = " | ".join(col_headers)
    sep_cols    = " | ".join("---" for _ in all_labels)
    lines += [f"| Test | Description | Level | {header_cols} |",
              f"|------|-------------|-------|{sep_cols}|"]

    for name in test_order:
        level = test_levels.get(name, "integration")
        desc  = test_descs.get(name, "")
        cells = []
        for lbl in all_labels:
            _, ok = results_map[name].get(lbl, (False, False))
            cells.append("✅" if ok else "❌")
        lines.append(f"| {name} | {desc} | `{level}` | {' | '.join(cells)} |")
    lines.append("")

    # Failures detail
    failures_found = False
    for label in all_labels:
        for entry in device_entries:
            if entry["label"] != label:
                continue
            failed = [t for t in entry.get("results", []) if not t.get("ok")]
            if not failed:
                continue
            if not failures_found:
                lines += ["## Failures", ""]
                failures_found = True
            stale_note = f" (last-good {stale_ts.get(label, '')})" if label in stale_labels else ""
            lines += [f"### {label}{stale_note}", ""]
            for t in failed:
                lines.append(f"- ❌ **{t['name']}**: {t.get('description', '')}")
                for a in t.get("assertions", []):
                    if a.get("status") != "PASS":
                        detail = f" — {a['detail']}" if a.get("detail") else ""
                        lines.append(f"  - {a.get('description', '')}{detail}")
            lines.append("")

    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"    wrote {out}")


def _write_live_results_md(status_dir: Path, now: str, device_entries: list,
                           live_dir: Path = None) -> dict:
    """Write per-env live-results files in status_dir. Returns {env: Path} dict."""
    if not device_entries:
        return {}

    by_env: dict = {}
    for entry in device_entries:
        env = entry.get("env", "unknown")
        by_env.setdefault(env, []).append(entry)

    # Reference mtime: the current platform's PC live results JSON. Used below to
    # detect whether a non-PC device was tested in this run or in a previous one.
    run_ref_mtime = None
    if live_dir is not None:
        pc_json = live_dir / f"live-results-pc-{CURRENT_PC_PLATFORM}.json"
        try:
            run_ref_mtime = pc_json.stat().st_mtime
        except OSError:
            pass

    written: dict = {}
    for env, entries in by_env.items():
        # Skip PC-platform MD files for other operating systems: the JSON data for
        # foreign platforms may exist in git (committed from CI) but the MD should
        # only be written by the machine that actually ran those tests.
        if env.startswith("pc-") and env != f"pc-{CURRENT_PC_PLATFORM}":
            continue

        # Skip non-PC (ESP32) MD files when the live JSON predates the current PC
        # run by more than 30 minutes — the device was not tested in this session.
        if not env.startswith("pc-") and run_ref_mtime is not None and live_dir is not None:
            esp_json_mtime = None
            for p in sorted(live_dir.glob(f"live-results-{env}-MM-*.json")):
                if "last-good" not in p.name:
                    try:
                        mt = p.stat().st_mtime
                        if esp_json_mtime is None or mt > esp_json_mtime:
                            esp_json_mtime = mt
                    except OSError:
                        pass
            # No current JSON (only last-good) means the device was never tested in
            # this run, or the run failed and left only the stale last-good backup.
            if esp_json_mtime is None or (run_ref_mtime - esp_json_mtime) > 1800:
                continue

        out = status_dir / f"live-results-{env}.md"
        _write_single_env_results(out, now, entries)
        written[env] = out

    return written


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

    live_files = _write_live_results_md(status_dir, now, device_entries, live_dir)

    _write_index_md(
        status_dir / "index.md", now, test_json, device_entries, live_files, devices
    )
    _write_deploy_summary_md(
        status_dir / "deploy-summary.md", now, devices
    )

    print("    PASS: summarise.py", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
