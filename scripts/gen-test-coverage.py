#!/usr/bin/env python3
"""
gen-test-coverage.py — generate a per-module test coverage table from test-results.json.

Usage:
    python3 scripts/gen-test-coverage.py [test-results.json]

Output: markdown table written to stdout.  Redirect to a file or pipe into a doc page.

The script extracts the component name from each test case name.  Most test names
follow the pattern  "ComponentName - description"  (space-dash-space separator).
Integration, pipeline, and ad-hoc tests are grouped under their own labels.
"""

import json
import sys
import re
from collections import defaultdict

RESULTS_PATH = sys.argv[1] if len(sys.argv) > 1 else "build-logs/test-results.json"

# Patterns that override the default " - " split, matched in order.
# Each tuple: (regex applied to full test name, replacement group label)
PREFIX_OVERRIDES = [
    (re.compile(r"^integration/"), "integration"),
    (re.compile(r"^Preview pipeline"), "PreviewModule"),
    (re.compile(r"^Phase \d+ pipeline"), "pipeline"),
    (re.compile(r"^phase \d+"), "system"),
    (re.compile(r"^sprint\d+/[A-Z\d]+: SystemStatusModule"), "SystemStatusModule"),
    (re.compile(r"^sprint\d+/[A-Z\d]+: WifiApModule"), "WifiApModule"),
    (re.compile(r"^sprint\d+/[A-Z\d]+: ModuleManager"), "ModuleManager"),
    (re.compile(r"^sprint\d+/[A-Z\d]+: SineEffectModule"), "SineEffectModule"),
    (re.compile(r"^sprint\d+/[A-Z\d]+: BrightnessModifierModule"), "BrightnessModifierModule"),
    (re.compile(r"^sprint\d+/"), "StatefulModule"),
    (re.compile(r"^LogLevel|^logLevel"), "Logger"),
    (re.compile(r"^Health check"), "Scheduler"),
    (re.compile(r"^EditStr"), "StatefulModule"),
    (re.compile(r"^healthReport"), "StatefulModule"),
    (re.compile(r"^getControlValues"), "StatefulModule"),
    (re.compile(r"^getStateJson|^pixelSnapshot|^snapshot"), "ModuleManager"),
]


def extract_component(name: str) -> str:
    for pattern, label in PREFIX_OVERRIDES:
        if pattern.match(name):
            return label
    # Default: take everything before first " - "
    if " - " in name:
        return name.split(" - ", 1)[0].strip()
    return name.strip()


def main():
    try:
        with open(RESULTS_PATH) as f:
            data = json.load(f)
    except FileNotFoundError:
        print(f"ERROR: {RESULTS_PATH} not found.  Run the test suite first.", file=sys.stderr)
        sys.exit(1)

    cases = data.get("cases", [])
    total = data.get("total", len(cases))
    passed = data.get("passed", sum(1 for c in cases if c.get("status") == "passed"))
    failed = data.get("failed", total - passed)

    by_component: dict[str, list[dict]] = defaultdict(list)
    for case in cases:
        comp = extract_component(case["name"])
        by_component[comp].append(case)

    # Sort components: alphabetical, with "integration", "pipeline", "system" last
    def sort_key(c):
        order = {"integration": "zzz1", "pipeline": "zzz2", "system": "zzz3", "Logger": "zzz4"}
        return order.get(c, c.lower())

    components = sorted(by_component.keys(), key=sort_key)

    print(f"# Test Coverage\n")
    print(f"Generated from `{RESULTS_PATH}` — {total} total, {passed} passed, {failed} failed.\n")
    print(f"| Component | Tests | Passed | Failed |")
    print(f"|-----------|------:|-------:|-------:|")

    for comp in components:
        comp_cases = by_component[comp]
        comp_total = len(comp_cases)
        comp_passed = sum(1 for c in comp_cases if c.get("status") == "passed")
        comp_failed = comp_total - comp_passed
        status = "" if comp_failed == 0 else " ⚠"
        print(f"| {comp}{status} | {comp_total} | {comp_passed} | {comp_failed} |")

    print(f"\n**Total: {total} tests, {passed} passed, {failed} failed.**\n")

    print("## Test cases by component\n")
    for comp in components:
        comp_cases = by_component[comp]
        print(f"### {comp}\n")
        for case in comp_cases:
            icon = "✅" if case.get("status") == "passed" else "❌"
            print(f"- {icon} {case['name']}")
        print()


if __name__ == "__main__":
    main()
