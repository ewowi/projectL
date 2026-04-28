#!/usr/bin/env python3
"""deploy/summarise.py — parse deploy log files and generate docs/status/*.md.

Usage: python3 deploy/summarise.py [--help]

Reads logs under deploy/{build,test,flash,live,run}/ and produces:
  docs/status/index.md          — cross-device status hub (unit tests, live tests, mem, fps)
  docs/status/deploy-summary.md — build/flash/run/live pipeline table
  docs/status/live-results.md   — multi-device live test matrix

Output: docs/status/index.md, docs/status/deploy-summary.md, docs/status/live-results.md
"""
import sys

sys.dont_write_bytecode = True

import argparse
import datetime
import json
import os
import re
from pathlib import Path

sys.path.insert(0, ".")
from deploy._lib import load_devices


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


def _load_live_data(live_dir: Path) -> tuple[list, str]:
    """Return (device_entries, timestamp) from live-results-all.json or last-good."""
    all_path = live_dir / "live-results-all.json"
    all_last = live_dir / "live-results-all-last-good.json"
    for p in [all_path, all_last]:
        if p.exists():
            try:
                d = json.load(open(p))
                return d.get("devices", []), d.get("timestamp", "")
            except Exception:
                pass
    return [], ""


def _write_index_md(out: Path, now: str, devices: list, test_json: str,
                    device_entries: list) -> None:
    """Write docs/status/index.md — one row per device."""
    # Unit test summary (global — same binary for all targets)
    ut_total = ut_passed = ut_failed = 0
    if os.path.exists(test_json):
        d = json.load(open(test_json))
        ut_total  = d.get("total", 0)
        ut_passed = d.get("passed", 0)
        ut_failed = d.get("failed", 0)
    ut_cell = (f"{'✅' if ut_failed == 0 else '❌'} {ut_passed}/{ut_total}"
               if ut_total else "—")

    # Build per-device live result lookup: label -> (n_pass, n_total, current)
    live_by_label: dict = {}
    for entry in device_entries:
        label   = entry["label"]
        results = entry.get("results", [])
        n_pass  = sum(1 for r in results if r.get("ok"))
        n_total = len(results)
        current = entry.get("current", True)
        dev     = entry.get("device", {})
        live_by_label[label] = {
            "n_pass":  n_pass,
            "n_total": n_total,
            "current": current,
            "heap":    dev.get("heap_free_kb"),
            "fps":     dev.get("fps"),
        }

    lines = [f"# Status — {now}", "",
             "| Device | Type | Unit Tests | Live Tests | Mem Free (KB) | FPS |",
             "|--------|------|-----------|-----------|---------------|-----|"]

    for d in [d for d in devices if d.get("test")]:
        dtype       = d.get("type", "esp32")
        device_name = d.get("device_name", d.get("env", "pc"))
        live        = live_by_label.get(device_name, {})

        if live:
            n_pass  = live["n_pass"]
            n_total = live["n_total"]
            current = live["current"]
            lt_icon = "✅" if (current and n_pass == n_total) else "❌"
            lt_cell = f"{lt_icon} {n_pass}/{n_total}" + ("" if current else " \\*")
            heap    = live["heap"]
            fps     = live["fps"]
        else:
            lt_cell = "—"
            heap    = fps = None

        heap_cell = f"{heap:.0f}" if heap is not None else "—"
        fps_cell  = f"{fps:,}"   if fps  is not None else "—"

        lines.append(
            f"| {device_name} | {dtype} | {ut_cell} | {lt_cell} | {heap_cell} | {fps_cell} |"
        )

    lines += ["",
              "> \\* stale — result from last-good run", "",
              "[Deploy pipeline](deploy-summary.md) —"
              " [Unit tests](test-results.md) —"
              " [Live tests](live-results.md)"]

    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(lines) + "\n")
    print(f"    wrote {out}")


def _write_deploy_summary_md(out: Path, now: str, devices: list) -> None:
    """Write docs/status/deploy-summary.md — pipeline table only."""
    lines = [f"# Deploy Summary — {now}", "",
             "| Device | Type | Build | Flash | Run | Live |",
             "|--------|------|-------|-------|-----|------|"]

    for d in [d for d in devices if d.get("test")]:
        dtype       = d.get("type", "esp32")
        env         = d.get("env", "pc")
        mac_raw     = d.get("mac", "").replace(":", "")
        mac_id      = "MM-" + mac_raw[-4:].upper() if mac_raw else "unknown"
        device_name = d.get("device_name", env)

        if dtype == "pc":
            build = log_status("deploy/build/pc/build.log")
            flash = None
            run   = log_status("deploy/run/run-pc.log")
            live  = log_status("deploy/live/live-pc.log")
        else:
            build = log_status(f"deploy/build/esp32/{env}/build.log")
            flash = log_status(f"deploy/flash/flash-{env}-{mac_id}.log")
            run   = log_status(f"deploy/run/run-{env}-{mac_id}.log")
            live  = log_status(f"deploy/live/live-{env}-{mac_id}.log")

        lines.append(
            f"| {device_name} | {dtype} | {icon(build)} | {icon(flash)} | {icon(run)} | {icon(live)} |"
        )

    lines += ["",
              "See [Status index](index.md) for unit tests, live tests, and performance.",
              "See [Live tests](live-results.md) for test-by-test breakdown."]

    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(lines) + "\n")
    print(f"    wrote {out}")


def _short_chip(model: str) -> str:
    """Shorten chip model string: 'ESP32-S3 Rev 2' -> 'ESP32-S3'."""
    return re.split(r'\s+[Rr]ev', model.strip())[0].strip()


def _write_live_results_md(out: Path, now: str, device_entries: list) -> None:
    """Write docs/status/live-results.md — multi-device test matrix by device type."""
    if not device_entries:
        return

    # Group by type; PC first, then ESP32
    groups: dict = {}
    for entry in device_entries:
        t = entry.get("type", "esp32")
        groups.setdefault(t, []).append(entry)
    type_order = ["pc"] + [t for t in groups if t != "pc"]

    # Collect ordered test names (global across all devices)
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

    # Build result lookup: test_name -> {label -> (current, ok)}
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
    overall_icon = "✅" if n_all_pass == total_tests else "❌"

    lines = [f"# Live Test Results — {now}", "",
             f"{overall_icon} **{n_all_pass}/{total_tests} tests pass on all devices**", ""]

    for label in sorted(stale_labels):
        lines.append(f"> \\* {label} — result from last-good run ({stale_ts.get(label, '')})")
    if stale_labels:
        lines.append("")

    # One section per device type
    for dtype in type_order:
        if dtype not in groups:
            continue
        group_entries = groups[dtype]
        group_labels  = [e["label"] for e in group_entries]
        section_title = "PC" if dtype == "pc" else "ESP32"
        lines += [f"## {section_title}", ""]

        col_headers = []
        for e in group_entries:
            lbl  = e["label"]
            chip = _short_chip(e.get("device", {}).get("chip_model", "")) if dtype != "pc" else ""
            col  = f"{lbl} ({chip})" if chip else lbl
            if lbl in stale_labels:
                col += " \\*"
            col_headers.append(col)

        header_cols = " | ".join(col_headers)
        sep_cols    = " | ".join("---" for _ in group_labels)
        lines += [f"| Test | Description | Level | {header_cols} |",
                  f"|------|-------------|-------|{sep_cols}|"]

        for name in test_order:
            level = test_levels.get(name, "integration")
            desc  = test_descs.get(name, "")
            cells = []
            for lbl in group_labels:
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
    out.write_text("\n".join(lines) + "\n")
    print(f"    wrote {out}")


def main():
    argparse.ArgumentParser(description="Generate docs/status/*.md").parse_args()

    print("==> generating docs/status/*.md", file=sys.stderr)

    devices = load_devices()
    now     = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    live_dir = Path("deploy/live")
    test_json = "deploy/test/test-results.json"

    device_entries, _ts = _load_live_data(live_dir)

    # Fallback: reconstruct from per-device files (pre-Sprint-4 layout).
    if not device_entries:
        all_test_devices = [d for d in devices if d.get("test")]
        for d in all_test_devices:
            dtype   = d.get("type", "esp32")
            env     = d.get("env", "pc")
            mac_raw = d.get("mac", "").replace(":", "")
            mac_id  = "MM-" + mac_raw[-4:].upper() if mac_raw else "unknown"
            label   = d.get("device_name", env)
            if dtype == "pc":
                cur  = live_dir / "live-results-pc.json"
                last = live_dir / "live-results-pc-last-good.json"
            else:
                cur  = live_dir / f"live-results-{env}-{mac_id}.json"
                last = live_dir / f"live-results-{env}-{mac_id}-last-good.json"
            for path, current in [(cur, True), (last, False)]:
                if path.exists():
                    try:
                        r = json.load(open(path))
                        device_entries.append({"label": label, "current": current,
                                               "type": dtype, "env": env, **r})
                        break
                    except Exception:
                        pass

    Path("docs/status").mkdir(parents=True, exist_ok=True)

    _write_index_md(
        Path("docs/status/index.md"), now, devices, test_json, device_entries
    )
    _write_deploy_summary_md(
        Path("docs/status/deploy-summary.md"), now, devices
    )
    _write_live_results_md(
        Path("docs/status/live-results.md"), now, device_entries
    )

    print("    PASS: summarise.py", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
