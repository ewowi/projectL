#!/usr/bin/env python3
"""deploy/mcp_server.py — MCP server for the projectMM deploy pipeline.

Exposes build, flash, test, and status tools so an AI agent (e.g. Claude
Code) can trigger firmware operations and read results without leaving the
conversation.

Usage:
  uv run --extra mcp deploy/mcp_server.py   # start the server (stdio transport)

See .mcp.json at the project root for the Claude Code configuration.
Requires: uv sync --extra mcp  (or uv run --extra mcp handles it automatically)

Tools exposed:
  run_all_pc       PC pipeline: build + unit tests + live tests + status docs
  run_all_devices  Full hardware pipeline: build + flash + live tests + status docs
  run_build        Build firmware for a single PlatformIO env or the PC target
  run_flash        Flash pre-built firmware to matching ESP32 devices
  run_livetest     Run live REST tests against devices
  run_summarise    Regenerate docs/status/*.md; return index.md
  read_status      Read current docs/status/index.md without running anything
  list_devices     List devices from deploy/devicelist.json
"""
import sys

sys.dont_write_bytecode = True

import json
import subprocess
from pathlib import Path

from mcp.server.fastmcp import FastMCP

PROJECT_ROOT = Path(__file__).parent.parent

mcp = FastMCP("projectMM Deploy")


def _run(cmd: list[str]) -> str:
    """Run a command from the project root; return combined stdout+stderr."""
    result = subprocess.run(
        cmd,
        capture_output=True,
        text=True,
        cwd=str(PROJECT_ROOT),
    )
    output = (result.stdout + result.stderr).strip()
    if result.returncode != 0:
        output += f"\n\n[exit {result.returncode}]"
    return output


@mcp.tool()
def run_all_pc() -> str:
    """Run the full PC pipeline: CMake build + unit tests + PC live tests + status docs.

    No hardware required. Completes in under 90 s on a warm build.
    Runs buildToRun_pc.py then live_pc.py.
    Returns the combined stdout/stderr of the pipeline run.
    """
    out = _run(["uv", "run", "deploy/buildToRun_pc.py"])
    out += "\n" + _run(["uv", "run", "deploy/live_pc.py"])
    return out


@mcp.tool()
def run_build(target: str) -> str:
    """Build firmware for a single PlatformIO environment or the PC target.

    Args:
        target: PlatformIO env name (e.g. 'esp32dev', 'esp32s3_n16r8') or 'pc'.
    """
    return _run(["uv", "run", "deploy/build.py", "-target", target])


@mcp.tool()
def run_all_devices(flashfs: bool = False, group: str = "", workers: int = 4) -> str:
    """Run the full hardware pipeline: build + flash + live tests + status docs.

    Requires ESP32 devices connected via USB.
    Runs buildToRun_esp32.py (build + flash + verify) then live_esp32.py (live tests).

    Args:
        flashfs: Also flash the LittleFS filesystem image after firmware (default False).
        group: Limit to devices in this group (e.g. 'default'). Empty = all test:true.
        workers: Parallel flash/test workers (default 4).
    """
    build_cmd = ["uv", "run", "deploy/buildToRun_esp32.py", "--workers", str(workers)]
    if flashfs:
        build_cmd += ["--flashfs"]
    if group:
        build_cmd += ["--group", group]
    live_cmd = ["uv", "run", "deploy/live_esp32.py", "--workers", str(workers)]
    if group:
        live_cmd += ["--group", group]
    return _run(build_cmd) + "\n" + _run(live_cmd)


@mcp.tool()
def run_flash(group: str = "", env: str = "", workers: int = 4) -> str:
    """Flash pre-built firmware to matching ESP32 devices.

    Devices must be connected via USB. Run run_build first if firmware is stale.

    Args:
        group: Flash only devices in this group (e.g. 'default'). Empty = all test:true.
        env: Flash only devices with this PlatformIO env (e.g. 'esp32dev'). Empty = all.
        workers: Parallel flash workers (default 4).
    """
    cmd = ["uv", "run", "deploy/flash.py", "--workers", str(workers)]
    if group:
        cmd += ["-group", group]
    if env:
        cmd += ["-env", env]
    return _run(cmd)


@mcp.tool()
def run_livetest(device_type: str = "pc", group: str = "", workers: int = 4) -> str:
    """Run live REST tests against devices.

    PC: starts the server automatically, runs tests, then stops the server.
    ESP32: devices must already be running (flash first with run_flash).

    Args:
        device_type: 'pc' (default) or 'esp32'.
        group: Limit to devices in this group (e.g. 'default'). Empty = all test:true.
        workers: Parallel ESP32 test workers (default 4).
    """
    if device_type == "esp32":
        cmd = ["uv", "run", "deploy/live_esp32.py", "--workers", str(workers)]
        if group:
            cmd += ["--group", group]
    else:
        cmd = ["uv", "run", "deploy/live_pc.py"]
    return _run(cmd)


@mcp.tool()
def run_summarise() -> str:
    """Regenerate docs/status/*.md from the latest log and result files.

    Reads deploy/live/live-results-*.json and docs/status/test-results.md.
    Returns the contents of docs/status/index.md after generation.
    """
    _run(["uv", "run", "deploy/summarise.py"])
    index = PROJECT_ROOT / "docs/status/index.md"
    return index.read_text() if index.exists() else "(docs/status/index.md not found)"


@mcp.tool()
def read_status() -> str:
    """Read the current cross-device status table without running anything.

    Returns the last-generated docs/status/index.md (unit tests, live tests,
    mem free, FPS per device). Call run_summarise to refresh from the latest data.
    """
    index = PROJECT_ROOT / "docs/status/index.md"
    if not index.exists():
        return "docs/status/index.md not found — run run_summarise first."
    return index.read_text()


@mcp.tool()
def list_devices() -> str:
    """List all devices from deploy/devicelist.json.

    Returns the full device list including type, env, ip, mac, group, and test flag.
    """
    dl = PROJECT_ROOT / "deploy/devicelist.json"
    if not dl.exists():
        return "deploy/devicelist.json not found."
    return json.dumps(json.loads(dl.read_text()), indent=2)


@mcp.tool()
def run_script(script: str, args: list[str] = []) -> str:
    """Run any deploy or CI script with the given arguments.

    Equivalent to clicking a card in the Deploy UI. Use this to run individual
    scripts that are not covered by the higher-level orchestrator tools, or to
    run with specific arguments before analysing the output.

    Args:
        script: Path relative to project root, or a bare tool name.
                Examples: 'deploy/build.py', 'deploy/codeanalysis.py',
                          'pre-commit', 'scripts/esp32_footprint.py'
        args:   Argument list passed after 'uv run <script>'.
                Examples: ['-target', 'pc'], ['run', '--all-files'],
                          ['--log', 'deploy/build/esp32/esp32dev/build.log']

    Returns combined stdout+stderr of the run.
    """
    return _run(["uv", "run", script] + args)


@mcp.tool()
def read_log(pattern: str) -> str:
    """Read a deploy log file, returning its contents for analysis.

    Accepts an exact path or a glob pattern relative to the project root.
    When a pattern matches multiple files the most recently modified file is returned.
    Output is capped at 50 000 characters (tail) to stay within context limits.

    Common patterns:
      deploy/build/pc/macos/build.log
      deploy/build/esp32/esp32dev/build.log
      deploy/build/esp32/esp32s3_n16r8/build.log
      deploy/test/run-tests.log
      deploy/flash/flash-*.log
      deploy/flash/flashfs-*.log
      deploy/run/run-*.log
      deploy/live/live-pc-*.log
      deploy/live/live-esp32*.log
      docs/status/codeanalysis.md

    Args:
        pattern: Path or glob pattern relative to project root.
    """
    matches = sorted(
        PROJECT_ROOT.glob(pattern),
        key=lambda p: p.stat().st_mtime,
        reverse=True,
    )
    if not matches:
        return f"No file found matching: {pattern}"
    path = matches[0]
    content = path.read_text(errors="replace")
    cap = 50_000
    if len(content) > cap:
        content = f"[truncated — showing last {cap} chars]\n" + content[-cap:]
    return f"# {path.relative_to(PROJECT_ROOT)}\n\n{content}"


if __name__ == "__main__":
    mcp.run()
