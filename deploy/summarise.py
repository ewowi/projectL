#!/usr/bin/env python3
"""deploy/summarise.py — parse deploy log files and generate docs/status/deploy-summary.md.

Usage: python3 deploy/summarise.py [--help]

Reads logs under deploy/{build,test,flash,live,run}/ and produces a markdown
pass/fail table: rows = devices, columns = build / flash / run / live.

Output: docs/status/deploy-summary.md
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
from deploy.unittest import classify_test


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


def main():
    argparse.ArgumentParser(description="Generate docs/status/deploy-summary.md").parse_args()

    print("==> generating docs/status/deploy-summary.md", file=sys.stderr)

    devices = load_devices()
    now     = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    lines   = [f"# Deploy Summary — {now}", ""]

    test_json = "deploy/test/test-results.json"

    # ── Table ─────────────────────────────────────────────────────────────────
    lines += ["| Device | Type | Build | Flash | Run | Live |",
              "|---|---|---|---|---|---|"]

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

        lines.append(f"| {device_name} | {dtype} | {icon(build)} | {icon(flash)} | {icon(run)} | {icon(live)} |")

    lines += [""]

    # ── Unit test detail ───────────────────────────────────────────────────────
    if os.path.exists(test_json):
        d = json.load(open(test_json))
        total = d.get("total", 0)
        passed = d.get("passed", 0)
        failed = d.get("failed", 0)
        ut_icon = "✅" if failed == 0 else "❌"

        cases = d.get("cases", [])
        LEVELS = ["smoke", "format", "behavioral", "integration"]
        level_counts = {lv: sum(1 for c in cases if classify_test(c["name"]) == lv)
                        for lv in LEVELS}

        lines += ["## Unit Tests", "",
                  f"{ut_icon} **{passed}/{total} passed** — see [full test-results](test-results.md)", "",
                  "| Level | Count |",
                  "|-------|-------|"]
        for lv in LEVELS:
            lines.append(f"| `{lv}` | {level_counts[lv]} |")
        lines.append("")

        if failed > 0:
            lines.append("**Failed cases:**")
            for c in cases:
                if c.get("status") != "passed":
                    lines.append(f"- ❌ {c['name']}")
            lines.append("")

    # ── Live test detail ───────────────────────────────────────────────────────
    # Build a lookup: device_label → (current_json_path, last_good_json_path)
    live_dir = Path("deploy/live")
    all_test_devices = [d for d in devices if d.get("test")]
    device_labels = []
    device_result_paths = {}  # label → (current_path, last_good_path)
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
        device_labels.append(label)
        device_result_paths[label] = (cur, last)

    # Collect test names/descriptions from any available JSON (current or last-good).
    test_order = []
    test_descs = {}
    for label in device_labels:
        cur, last = device_result_paths[label]
        for p in [cur, last]:
            if not p.exists():
                continue
            try:
                r = json.load(open(p))
                for t in r.get("results", []):
                    name = t.get("name", "?")
                    if name not in test_descs:
                        test_order.append(name)
                        test_descs[name] = t.get("description", "")
            except Exception:
                pass
            break  # only need one source per device for discovery

    if test_order and device_labels:
        # Per-test, per-device results and level lookup.
        test_device_results = {name: {} for name in test_order}
        test_levels = {}
        for label in device_labels:
            cur, last = device_result_paths[label]
            if cur.exists():
                try:
                    r = json.load(open(cur))
                    for t in r.get("results", []):
                        n = t.get("name", "?")
                        if n in test_device_results:
                            test_device_results[n][label] = (True, bool(t.get("ok")), None)
                        if n not in test_levels and t.get("level"):
                            test_levels[n] = t["level"]
                except Exception:
                    pass
            elif last.exists():
                try:
                    r = json.load(open(last))
                    ts = r.get("timestamp", "")
                    for t in r.get("results", []):
                        n = t.get("name", "?")
                        if n in test_device_results:
                            test_device_results[n][label] = (False, bool(t.get("ok")), ts)
                        if n not in test_levels and t.get("level"):
                            test_levels[n] = t["level"]
                except Exception:
                    pass

        # Per-level summary for live tests
        live_levels = ["format", "behavioral", "integration"]
        live_level_counts = {lv: sum(1 for n in test_order if test_levels.get(n, "integration") == lv)
                             for lv in live_levels}

        lines += ["## Live System Tests", "",
                  "| Level | Tests | Description |",
                  "|-------|-------|-------------|",
                  f"| `format` | {live_level_counts['format']} | presence / format checks |",
                  f"| `behavioral` | {live_level_counts['behavioral']} | single-device behavior |",
                  f"| `integration` | {live_level_counts['integration']} | multi-module or cross-device pipeline |",
                  "",
                  "> See [Testing standards](../developer-guide/standards.md#test-complexity)"
                  " for the full classification guide.", ""]
        for name in test_order:
            desc    = test_descs[name]
            level   = test_levels.get(name, "integration")
            results = test_device_results[name]
            n_total = len(device_labels)
            # Only count devices that ran currently (not last-good) as passing.
            n_pass  = sum(1 for lbl in device_labels
                          if results.get(lbl, (False, False, None))[0]
                          and results.get(lbl, (False, False, None))[1])
            lt_icon = "✅" if n_pass == n_total else "❌"
            lines.append(f"### {name} — `{level}` — {desc}")
            lines.append("")
            lines.append(f"{lt_icon} **{n_pass}/{n_total} devices passed**")
            lines.append("")
            for label in device_labels:
                current, ok, ts = results.get(label, (False, False, None))
                if current and ok:
                    lines.append(f"- ✅ {label}")
                elif current and not ok:
                    lines.append(f"- ❌ {label}")
                elif ts:
                    lines.append(f"- ❌ {label} (last ✅ {ts})")
                else:
                    lines.append(f"- ❌ {label}")
            lines.append("")

    Path("docs/status").mkdir(parents=True, exist_ok=True)
    out = Path("docs/status/deploy-summary.md")
    out.write_text("\n".join(lines))
    print(f"    wrote {out}")
    print("    PASS: summarise.py", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
