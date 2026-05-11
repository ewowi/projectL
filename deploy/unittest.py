#!/usr/bin/env python3
"""deploy/unittest.py — run doctest suite and generate test-results.md.

Usage: python3 deploy/unittest.py [--help]

Outputs:
  deploy/test/run-tests.log       raw doctest output
  docs/status/test-results.md     human-readable; one section per test source file
  deploy/test/test-results.json   internal; written by C++ JsonReporter, not consumed externally
"""
import sys

sys.dont_write_bytecode = True

import argparse
import json
import re
import subprocess
from pathlib import Path

sys.path.insert(0, ".")
from deploy._lib import pc_platform

# Test complexity levels — used as inline badges in test-results.md.
#   smoke       — verifies only that the code does not crash (lifecycle tests)
#   format      — checks string/schema format; no behavior verified (trivial)
#   behavioral  — verifies actual module behavior: output values, state transitions
#   integration — multi-module pipeline, cross-module wiring, protocol correctness
_INTEGRATION_KEYS = ("pipeline", "loopback", "blend", "phase ", "integration",
                     "concurrent", "e2e", "two producers", "single producer",
                     "consumer sees", "checksum match", "both effects",
                     "blending", "preview pipeline", "cross-device")
_SMOKE_KEYS       = ("no crash", "should not crash", "does not crash",
                     "zero residue", "lifecycle", "does not write", "not write")
_FORMAT_KEYS      = ("format", "schema", "category is", "startswith",
                     "contains expected", "healthreport", "getschema",
                     "has no heap", "classsize")


def classify_test(name: str) -> str:
    n = name.lower()
    if any(k in n for k in _INTEGRATION_KEYS):
        return "integration"
    if any(k in n for k in _SMOKE_KEYS):
        return "smoke"
    if any(k in n for k in _FORMAT_KEYS):
        return "format"
    return "behavioral"


def run_tee(cmd, log_path, append=False, cwd=None):
    """Run cmd, stream output to stdout and log_path simultaneously."""
    mode = "a" if append else "w"
    with open(log_path, mode, encoding="utf-8") as f:
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=cwd)
        for raw in proc.stdout:
            text = raw.decode(errors="replace")
            sys.stdout.write(text)
            sys.stdout.flush()
            f.write(text)
        proc.wait()
    return proc.returncode


def _parse_scenario_log(log_path) -> list:
    """Parse [scenario]/measure/skip lines from run-tests.log.

    Returns a list of dicts: {name, steps: [{step, fps, skipped}]}.
    Only lines that start with '[scenario] ' or '  measure ' or '  skip    '
    are meaningful; all other log noise is ignored.
    """
    scenarios = []
    current = None
    for line in Path(log_path).read_text(errors="replace").splitlines():
        if line.startswith("[scenario] "):
            name = line[len("[scenario] "):].strip()
            current = {"name": name, "steps": []}
            scenarios.append(current)
        elif current and "  measure " in line:
            # "  measure STEP_NAME  fps=N (roots=N)"
            rest = line.split("measure ", 1)[-1].strip()
            parts = rest.split()
            step = parts[0] if parts else "?"
            fps = None
            for p in parts:
                if p.startswith("fps="):
                    v = p[4:]
                    if v not in ("n/a",):
                        try:
                            fps = int(float(v))
                        except ValueError:
                            pass
            current["steps"].append({"step": step, "fps": fps, "skipped": False})
        elif current and "  skip    " in line:
            # "  skip    STEP_NAME (reason)"
            rest = line.split("skip    ", 1)[-1].strip()
            step = rest.split("(")[0].strip()
            current["steps"].append({"step": step, "fps": None, "skipped": True})
    return scenarios


def main():
    argparse.ArgumentParser(description="Run unit tests").parse_args()

    plat = pc_platform()
    tests_bin = Path(f"deploy/build/pc/{plat}/tests") / ("tests.exe" if plat == "windows" else "tests")
    if not tests_bin.exists():
        print(f"ERROR: {tests_bin} not found — run deploy/build.py -target pc first",
              file=sys.stderr)
        return 1

    Path("deploy/test").mkdir(parents=True, exist_ok=True)
    log = Path("deploy/test/run-tests.log")
    print(f"==> unit tests -> {log}", file=sys.stderr)

    run_tee([str(tests_bin.resolve())], log)

    # Strip blank lines produced by the doctest runner
    raw = log.read_text(encoding="utf-8", errors="replace")
    log.write_text(
        "".join(line for line in raw.splitlines(keepends=True) if line.strip()),
        encoding="utf-8"
    )

    results_path = Path("deploy/test/test-results.json")
    if not results_path.exists():
        print("ERROR: deploy/test/test-results.json not written — JsonReporter missing?",
              file=sys.stderr)
        return 1

    data = json.loads(results_path.read_text())
    total  = data.get("total", 0)
    passed = data.get("passed", 0)
    failed = data.get("failed", 0)

    by_name = {c["name"]: c["status"] for c in data.get("cases", [])}

    # Human-readable titles for each test source file (used as section headings and anchors).
    FILE_TITLES = {
        "test_brightness_mod.cpp":    "Brightness Modifier",
        "test_controls_and_kv.cpp":   "Controls and KV Store",
        "test_coord3d.cpp":           "Coord3D and Pixel Addressing",
        "test_health_checks.cpp":     "Health Checks",
        "test_http_server.cpp":       "HTTP Server",
        "test_integration.cpp":       "REST and WebSocket Integration",
        "test_layers.cpp":            "Effect and Driver Layers",
        "test_memory_stats.cpp":      "Memory and Filesystem",
        "test_module_manager.cpp":    "Module Manager",
        "test_network.cpp":           "Network and WiFi",
        "test_preview_e2e.cpp":       "Preview Pipeline",
        "test_scheduler.cpp":         "Scheduler",
        "test_sine_effect.cpp":       "Sine Effect",
        "test_stateful_module.cpp":   "Stateful Module",
        "test_system_info.cpp":       "System Status",
        "test_system_utils.cpp":      "System Utility Modules",
        "test_logger.cpp":            "Logger",
        "test_scenarios.cpp":         "Scenario Replay",
        "test_techdebt.cpp":          "Code Analysis (classSize)",
        "test_websocket.cpp":         "WebSocket",
    }

    file_cases = {}
    for src in sorted(Path("tests").glob("test_*.cpp")):
        names = [m.group(1) for m in re.finditer(r'TEST_CASE\s*\(\s*"([^"]+)"', src.read_text())]
        if names:
            file_cases[src.name] = names

    import datetime
    now = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    LEVEL_BADGE = {
        "smoke":       "`smoke`",
        "format":      "`format`",
        "behavioral":  "`behavioral`",
        "integration": "`integration`",
    }
    LEVEL_DESC = {
        "smoke":       "no-crash / lifecycle only",
        "format":      "string or schema format checks",
        "behavioral":  "actual module behavior: output, state, counts",
        "integration": "multi-module pipeline or cross-device",
    }
    LEVELS = ["smoke", "format", "behavioral", "integration"]

    all_names = [n for names in file_cases.values() for n in names]
    level_counts = {lv: sum(1 for n in all_names if classify_test(n) == lv) for lv in LEVELS}

    lines = ["# Unit Test Results", "",
             f"**{total} total | {passed} passed | {failed} failed** — *{now}*", ""]

    # Per-level summary table
    lines += ["## By complexity", "",
              "| Level | Count | Description |",
              "|-------|-------|-------------|"]
    for lv in LEVELS:
        lines.append(f"| `{lv}` | {level_counts[lv]} | {LEVEL_DESC[lv]} |")
    lines += ["",
              "> See [Testing standards](../developer-guide/standards.md#test-complexity)"
              " for the full classification guide.", ""]

    for filename, names in file_cases.items():
        title = FILE_TITLES.get(filename, filename)
        fp = sum(1 for n in names if by_name.get(n) == "passed")
        ff = sum(1 for n in names if by_name.get(n) == "failed")
        icon = "✅" if ff == 0 else "❌"
        lines.append(f"## {title}")
        lines.append("")
        lines.append(f"{icon} **{fp}/{len(names)} passed** — `{filename}`")
        lines.append("")
        for name in names:
            s = by_name.get(name)
            ci = "✅" if s == "passed" else ("❌" if s == "failed" else "❓")
            badge = LEVEL_BADGE[classify_test(name)]
            lines.append(f"- {ci} {badge} {name}")
        lines.append("")

    # Scenarios section — parsed from stdout in run-tests.log.
    scenario_data = _parse_scenario_log(log)
    if scenario_data:
        lines += ["## Scenarios", "",
                  ("Unit tests replay each scenario file in-process via `ModuleManager` "
                   "(no HTTP server). The 2 test cases above exercise all scenario files; "
                   "the table below shows measured fps per step."),
                  "",
                  ("> On PC, heap stats are 0 (`pal::free_heap_kb()` returns 0). "
                   "Timing bounds are checked in-process; fps values are PC throughput "
                   "only, not representative of ESP32 performance."),
                  "",
                  "| Scenario | Step | fps (PC) |",
                  "|----------|------|----------|"]
        seen = set()
        for s in scenario_data:
            key = s["name"]
            if key in seen:
                continue  # deduplicate: base-pipeline runs twice (two TEST_CASEs)
            seen.add(key)
            for step in s["steps"]:
                if step.get("skipped"):
                    continue
                fps = f"{step['fps']:,}" if step.get("fps") is not None else "n/a"
                lines.append(f"| {s['name']} | {step['step']} | {fps} |")
        lines.append("")

    Path("docs/status").mkdir(parents=True, exist_ok=True)
    md = Path("docs/status/test-results.md")
    md.write_text("\n".join(lines), encoding="utf-8")
    print(f"    wrote {md} ({len(file_cases)} files, {total} cases)")

    print(file=sys.stderr)
    if failed == 0:
        print(f"    PASS: {passed}/{total} tests passed", file=sys.stderr)
        return 0
    else:
        print(f"    FAIL: {failed}/{total} tests failed", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
