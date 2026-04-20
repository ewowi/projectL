#!/usr/bin/env python3
"""deploy/unittest.py — run doctest suite and generate test-results.md.

Usage: python3 deploy/unittest.py [--help]

Outputs:
  deploy/test/run-tests.log       raw doctest output
  deploy/test/test-results.json   machine-readable results (written by JsonReporter)
  docs/status/test-results.md     human-readable; one section per test source file
"""
import sys
sys.dont_write_bytecode = True

import argparse, json, re, subprocess
from pathlib import Path


def run_tee(cmd, log_path, append=False):
    """Run cmd, stream output to stdout and log_path simultaneously."""
    mode = "a" if append else "w"
    with open(log_path, mode, encoding="utf-8") as f:
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        for raw in proc.stdout:
            text = raw.decode(errors="replace")
            sys.stdout.write(text)
            sys.stdout.flush()
            f.write(text)
        proc.wait()
    return proc.returncode


def main():
    argparse.ArgumentParser(description="Run unit tests").parse_args()

    win = sys.platform == "win32"
    tests_bin = Path("deploy/build/pc/tests") / ("tests.exe" if win else "tests")
    if not tests_bin.exists():
        print(f"ERROR: {tests_bin} not found — run deploy/build.py -target pc first",
              file=sys.stderr)
        return 1

    Path("deploy/test").mkdir(parents=True, exist_ok=True)
    log = Path("deploy/test/run-tests.log")
    print(f"==> unit tests -> {log}", file=sys.stderr)

    rc = run_tee([str(tests_bin)], log)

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
        "test_websocket.cpp":         "WebSocket",
    }

    file_cases = {}
    for src in sorted(Path("tests").glob("test_*.cpp")):
        names = [m.group(1) for m in re.finditer(r'TEST_CASE\s*\(\s*"([^"]+)"', src.read_text())]
        if names:
            file_cases[src.name] = names

    import datetime
    now = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    lines = ["# Unit Test Results", "",
             f"**{total} total | {passed} passed | {failed} failed** — *{now}*", ""]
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
            lines.append(f"- {ci} {name}")
        lines.append("")

    Path("docs/status").mkdir(parents=True, exist_ok=True)
    md = Path("docs/status/test-results.md")
    md.write_text("\n".join(lines))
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
