#!/usr/bin/env python3
"""deploy/summarise.py — parse deploy log files and generate docs/status/deploy-summary.md.

Usage: python3 deploy/summarise.py [--help]

Reads logs under deploy/{build,test,flash,live,run}/ and produces a markdown
pass/fail table: rows = devices, columns = build / flash / run / live.

Output: docs/status/deploy-summary.md
"""
import sys
sys.dont_write_bytecode = True

import argparse, datetime, json, os, re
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
    if status is True:  return "✅"
    if status is False: return "❌"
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
        total = d.get("total", 0); passed = d.get("passed", 0); failed = d.get("failed", 0)
        ut_icon = "✅" if failed == 0 else "❌"
        lines += ["## Unit Tests", "", f"{ut_icon} **{passed}/{total} passed**", ""]
        if failed > 0:
            lines.append("**Failed cases:**")
            for c in d.get("cases", []):
                if c.get("status") != "passed":
                    lines.append(f"- ❌ {c['name']}")
            lines.append("")

    # ── Live test detail ───────────────────────────────────────────────────────
    live_dir = Path("deploy/live")
    live_jsons = list(live_dir.glob("live-results-*.json")) if live_dir.exists() else []
    if live_jsons:
        test_order = []
        test_descs = {}
        test_devices = {}

        for p in sorted(live_jsons):
            try:
                r = json.load(open(p))
                label = p.stem.replace("live-results-", "")
                for t in r.get("results", []):
                    name = t.get("name", "?")
                    if name not in test_descs:
                        test_order.append(name)
                        test_descs[name] = t.get("description", "")
                        test_devices[name] = []
                    test_devices[name].append((label, bool(t.get("passed"))))
            except Exception:
                pass

        if test_order:
            lines += ["## Live System Tests", ""]
            for name in test_order:
                desc    = test_descs[name]
                entries = test_devices[name]
                n_total = len(entries)
                n_pass  = sum(1 for _, ok in entries if ok)
                lt_icon = "✅" if n_pass == n_total else "❌"
                lines.append(f"### {name} — {desc}")
                lines.append("")
                lines.append(f"{lt_icon} **{n_pass}/{n_total} devices passed**")
                lines.append("")
                for device_label, ok in entries:
                    lines.append(f"- {'✅' if ok else '❌'} {device_label}")
                lines.append("")

    Path("docs/status").mkdir(parents=True, exist_ok=True)
    out = Path("docs/status/deploy-summary.md")
    out.write_text("\n".join(lines))
    print(f"    wrote {out}")
    print("    PASS: summarise.py", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
