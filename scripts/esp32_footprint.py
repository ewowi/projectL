#!/usr/bin/env python3
"""
esp32_footprint.py — Parse ESP32 PlatformIO build log for flash/RAM usage,
compare to a baseline, check against budget caps, and write a Markdown report.

Usage:
  python3 scripts/esp32_footprint.py \\
      --log build-logs/build-esp32.log \\
      [--baseline .footprint-baseline.json] \\
      [--save-baseline .footprint-baseline.json] \\
      [--github-summary]

Exits 0 always — footprint regressions are warnings, not hard failures.
"""

import argparse
import json
import os
import re
import sys

# --------------------------------------------------------------------------- #
# Budget caps — update in docs/standards-and-guidelines.md if changed here.   #
# --------------------------------------------------------------------------- #
FLASH_BUDGET_BYTES = 1_048_576   # 1 MiB  (~80 % of 1 310 720 B total)
RAM_BUDGET_BYTES   =    65_536   # 64 KiB (~20 % of 327 680 B total static RAM)

# Yellow zone: warn when usage exceeds this fraction of the budget cap.
YELLOW_THRESHOLD = 0.90


# --------------------------------------------------------------------------- #
# Parsing                                                                       #
# --------------------------------------------------------------------------- #
# Matches:  RAM:   [=  ]  11.3% (used 36984 bytes from 327680 bytes)
# Matches:  Flash: [===]  51.7% (used 677325 bytes from 1310720 bytes)
_PATTERN = re.compile(
    r"^(RAM|Flash):\s+\[.*?\]\s+[\d.]+%\s+\(used\s+(\d+)\s+bytes\s+from\s+(\d+)\s+bytes\)",
    re.MULTILINE,
)


def parse_log(log_path: str) -> dict | None:
    """Return footprint dict, or None if the log has no size lines (e.g. build failed)."""
    try:
        text = open(log_path).read()
    except FileNotFoundError:
        print(f"WARNING: log file not found: {log_path}", file=sys.stderr)
        return None

    results = {}
    for m in _PATTERN.finditer(text):
        kind = m.group(1).lower()   # "ram" or "flash"
        results[f"{kind}_bytes"] = int(m.group(2))
        results[f"{kind}_total"] = int(m.group(3))

    for key in ("ram_bytes", "ram_total", "flash_bytes", "flash_total"):
        if key not in results:
            print(f"WARNING: could not parse '{key}' from {log_path} — build may have failed",
                  file=sys.stderr)
            return None

    return results


def load_baseline(path: str) -> dict | None:
    if not path or not os.path.exists(path):
        return None
    try:
        return json.load(open(path))
    except Exception as e:
        print(f"WARNING: could not load baseline {path}: {e}", file=sys.stderr)
        return None


def save_baseline(path: str, data: dict) -> None:
    with open(path, "w") as f:
        json.dump(data, f, indent=2)
        f.write("\n")


# --------------------------------------------------------------------------- #
# Formatting helpers                                                            #
# --------------------------------------------------------------------------- #
def _kb(n: int) -> str:
    return f"{n / 1024:.1f} KiB"


def _pct(used: int, total: int) -> str:
    return f"{used / total * 100:.1f}%"


def _badge(used: int, budget: int) -> str:
    ratio = used / budget
    if ratio > 1.0:
        return "❌ over budget"
    if ratio > YELLOW_THRESHOLD:
        return "🟡 near limit"
    return "✅ within budget"


def _delta_str(current: int, baseline: int) -> str:
    diff = current - baseline
    if diff == 0:
        return "±0 B"
    sign = "+" if diff > 0 else ""
    return f"{sign}{diff:,} B ({sign}{_kb(diff)})"


# --------------------------------------------------------------------------- #
# Report                                                                        #
# --------------------------------------------------------------------------- #
def build_report(current: dict, baseline: dict | None) -> str:
    flash_used  = current["flash_bytes"]
    flash_total = current["flash_total"]
    ram_used    = current["ram_bytes"]
    ram_total   = current["ram_total"]

    flash_badge = _badge(flash_used, FLASH_BUDGET_BYTES)
    ram_badge   = _badge(ram_used,   RAM_BUDGET_BYTES)

    lines = ["## ESP32 Footprint Report", ""]

    # Main table
    lines += [
        "| Metric | Used | Total | % used | Budget | Status |",
        "|---|---|---|---|---|---|",
        f"| Flash | {flash_used:,} B ({_kb(flash_used)}) | {flash_total:,} B | {_pct(flash_used, flash_total)} | {_kb(FLASH_BUDGET_BYTES)} | {flash_badge} |",
        f"| Static RAM | {ram_used:,} B ({_kb(ram_used)}) | {ram_total:,} B | {_pct(ram_used, ram_total)} | {_kb(RAM_BUDGET_BYTES)} | {ram_badge} |",
        "",
    ]

    # Delta table (only when baseline is available)
    if baseline:
        flash_delta = _delta_str(flash_used, baseline.get("flash_bytes", flash_used))
        ram_delta   = _delta_str(ram_used,   baseline.get("ram_bytes",   ram_used))
        lines += [
            "### Delta vs baseline (last `main` build)",
            "",
            "| Metric | Delta |",
            "|---|---|",
            f"| Flash | {flash_delta} |",
            f"| Static RAM | {ram_delta} |",
            "",
        ]
    else:
        lines += [
            "> No baseline found — this is the first recorded build.",
            "> The current numbers will be saved as the new baseline.",
            "",
        ]

    lines += [
        f"Budget caps: Flash ≤ {_kb(FLASH_BUDGET_BYTES)}, "
        f"Static RAM ≤ {_kb(RAM_BUDGET_BYTES)}. "
        f"🟡 near limit = > {int(YELLOW_THRESHOLD * 100)}% of cap. "
        "Thresholds: `scripts/esp32_footprint.py`.",
    ]

    return "\n".join(lines) + "\n"


# --------------------------------------------------------------------------- #
# Main                                                                          #
# --------------------------------------------------------------------------- #
def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--log",           required=True,  help="Path to build-esp32.log")
    parser.add_argument("--baseline",      default=None,   help="Path to baseline JSON (optional)")
    parser.add_argument("--save-baseline", default=None,   help="Save updated baseline JSON here")
    parser.add_argument("--github-summary", action="store_true",
                        help="Append Markdown to $GITHUB_STEP_SUMMARY")
    args = parser.parse_args()

    current = parse_log(args.log)
    if current is None:
        print("WARNING: footprint data unavailable — skipping report (build may have failed)",
              file=sys.stderr)
        sys.exit(0)

    baseline = load_baseline(args.baseline)
    report   = build_report(current, baseline)

    # Always print to stdout.
    print(report)

    # Append to GitHub step summary if requested and the env var is set.
    if args.github_summary:
        summary_path = os.environ.get("GITHUB_STEP_SUMMARY")
        if summary_path:
            with open(summary_path, "a") as f:
                f.write(report)

    # Save updated baseline.
    if args.save_baseline:
        save_baseline(args.save_baseline, current)
        print(f"Baseline saved to {args.save_baseline}", file=sys.stderr)


if __name__ == "__main__":
    main()
