#!/usr/bin/env python3
"""
scenario.py -- run declarative pipeline scenarios against a live projectMM device.

Each scenario is a JSON file in deploy/test/scenarios/. Steps are executed via
REST; after each step marked "measure": true the runner waits for the scheduler's
1-second timing window to elapse, then collects heap and per-module timing from
GET /api/system.

Results are appended to deploy/test/scenario-results.json (one entry per run).
A separate baseline file (deploy/test/scenario-baseline.json) stores the last
accepted measurement per scenario/step/device and is committed to the repo.

Usage:
    python3 deploy/scenario.py                                   # all scenarios, PC
    python3 deploy/scenario.py --scenario base-pipeline          # one scenario
    python3 deploy/scenario.py --host 192.168.4.1                # ESP32
    python3 deploy/scenario.py --compare-baseline                # diff vs baseline
    python3 deploy/scenario.py --update-baseline                 # accept as new baseline
    python3 deploy/scenario.py --list                            # print available scenarios
"""

import argparse
import datetime
import json
import os
import sys
import time
import urllib.error
import urllib.request

# ---------------------------------------------------------------------------
# Paths
# ---------------------------------------------------------------------------

_HERE = os.path.dirname(os.path.abspath(__file__))
_REPO = os.path.dirname(_HERE)
SCENARIOS_DIR   = os.path.join(_HERE, "test", "scenarios")
RESULTS_FILE    = os.path.join(_HERE, "test", "scenario-results.json")
BASELINE_FILE   = os.path.join(_HERE, "test", "scenario-baseline.json")
MAX_STORED_RUNS = 20   # trim oldest entries beyond this count per scenario/device

# ---------------------------------------------------------------------------
# Minimal REST client (mirrors live_suite.Client; no external deps)
# ---------------------------------------------------------------------------

class Client:
    def __init__(self, host: str = "localhost", port: int = 80):
        self.base = f"http://{host}:{port}"

    def _request(self, method: str, path: str, body: dict = None) -> dict:
        url = self.base + path
        data = json.dumps(body).encode() if body is not None else None
        req = urllib.request.Request(url, data=data, method=method)
        if data:
            req.add_header("Content-Type", "application/json")
        try:
            with urllib.request.urlopen(req, timeout=10) as resp:
                return json.loads(resp.read().decode())
        except urllib.error.HTTPError as e:
            try:
                return json.loads(e.read().decode())
            except Exception:
                return {"ok": False, "error": f"HTTP {e.code}"}
        except Exception as e:
            return {"ok": False, "error": str(e)}

    def get(self, path: str) -> dict:
        return self._request("GET", path)

    def post(self, path: str, body: dict) -> dict:
        return self._request("POST", path, body)

    def patch(self, path: str, body: dict) -> dict:
        return self._request("PATCH", path, body)

    def delete(self, path: str) -> dict:
        return self._request("DELETE", path)

    def system(self) -> dict:
        return self.get("/api/system")

    def add_module(self, type_: str, id_: str, *,
                   parent_id: str = None,
                   props: dict = None,
                   inputs: dict = None) -> dict:
        body: dict = {"type": type_, "id": id_}
        if parent_id:
            body["parent_id"] = parent_id
        if props:
            body["props"] = props
        if inputs:
            body["inputs"] = inputs
        return self.post("/api/modules", body)

    def set_control(self, id_: str, key: str, value) -> dict:
        return self.post("/api/control", {"id": id_, "key": key, "value": value})

    def set_input(self, id_: str, input_key: str, target_id: str) -> dict:
        return self.patch(f"/api/modules/{id_}", {"inputs": {input_key: target_id}})

    def delete_all_non_infra(self, max_passes: int = 10):
        infra = {"NetworkModule", "SystemStatusModule", "WifiStaModule",
                 "WifiApModule", "DeviceDiscoveryModule"}
        for _ in range(max_passes):
            mods = {m["id"]: m for m in self.system().get("modules", [])}
            any_deleted = False
            for id_, mod in list(mods.items()):
                if mod.get("type", "") in infra:
                    continue
                if self.delete(f"/api/modules/{id_}").get("ok"):
                    any_deleted = True
            if not any_deleted:
                break
        time.sleep(0.2)

# ---------------------------------------------------------------------------
# Metrics collection
# ---------------------------------------------------------------------------

def _parse_health(health: str) -> dict:
    result: dict = {}
    for part in health.split():
        if "=" not in part:
            continue
        k, _, v = part.partition("=")
        try:
            result[k] = int(v)
        except ValueError:
            try:
                result[k] = float(v)
            except ValueError:
                result[k] = v
    return result


def collect_metrics(client: Client, settle_s: float) -> dict:
    """Wait for the 1-second timing window then sample /api/system."""
    time.sleep(settle_s)
    data = client.system()
    metrics: dict = {}

    # Top-level fields from SystemStatusModule.fillSystemJson()
    for key in ("heap_free_kb", "heap_used_kb", "system_fps", "core_temp"):
        if key in data:
            metrics[key] = data[key]

    # max_alloc_kb and frag_pct come from the sysinfo module health string.
    for mod in data.get("modules", []):
        if mod.get("type") == "SystemStatusModule":
            h = _parse_health(mod.get("health", ""))
            for key in ("max_alloc_kb", "frag_pct"):
                if key in h:
                    metrics[key] = h[key]
            break

    # Per-module timing: id -> ms_per_tick
    modules_timing: dict = {}
    for mod in data.get("modules", []):
        mid = mod.get("id", "")
        mpt = mod.get("ms_per_tick")
        if mid and mpt is not None:
            modules_timing[mid] = round(mpt, 4)
    if modules_timing:
        metrics["modules_ms_per_tick"] = modules_timing

    return metrics

# ---------------------------------------------------------------------------
# Scenario file loading
# ---------------------------------------------------------------------------

def load_scenario(path: str) -> dict:
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    parent_name = data.get("extends")
    if parent_name:
        parent_path = find_scenario(parent_name)
        with open(parent_path, encoding="utf-8") as f:
            parent = json.load(f)
        # Child metadata wins; parent steps run first, child steps appended.
        merged = {**parent, **data}
        merged["steps"] = list(parent.get("steps", [])) + list(data.get("steps", []))
        data = merged
    return data


def find_scenario(name: str) -> str:
    """Return the path for a scenario by name or filename stem."""
    candidate = os.path.join(SCENARIOS_DIR, name)
    if os.path.isfile(candidate):
        return candidate
    candidate += ".json"
    if os.path.isfile(candidate):
        return candidate
    raise FileNotFoundError(f"Scenario not found: {name!r} (looked in {SCENARIOS_DIR})")


def list_scenarios() -> list:
    if not os.path.isdir(SCENARIOS_DIR):
        return []
    return sorted(
        f for f in os.listdir(SCENARIOS_DIR)
        if f.endswith(".json")
    )

# ---------------------------------------------------------------------------
# Step execution
# ---------------------------------------------------------------------------

def execute_step(client: Client, step: dict) -> dict:
    """
    Execute one scenario step. Returns {"ok": bool, "error": str (if failed)}.
    Unrecognised op or missing type/id are treated as non-fatal warnings.
    """
    op = step.get("op")
    if op == "add_module":
        result = client.add_module(
            step["type"], step["id"],
            parent_id=step.get("parent_id"),
            props=step.get("props"),
            inputs=step.get("inputs"),
        )
        # Treat 409 / "already exists" as success so re-runs are idempotent.
        if not result.get("ok") and "already exists" in result.get("error", ""):
            return {"ok": True, "existed": True}
        return result
    elif op == "set_control":
        return client.set_control(step["id"], step["key"], step["value"])
    elif op == "set_input":
        return client.set_input(step["id"], step["input_key"], step["target_id"])
    else:
        return {"ok": False, "error": f"unknown op: {op!r}"}

# ---------------------------------------------------------------------------
# Baseline helpers
# ---------------------------------------------------------------------------

def _load_json_file(path: str, default):
    if not os.path.isfile(path):
        return default
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def _save_json_file(path: str, data) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2)
        f.write("\n")


def _baseline_key(scenario_name: str, step_name: str, device: str) -> str:
    return f"{scenario_name}/{step_name}/{device}"

# ---------------------------------------------------------------------------
# Comparison
# ---------------------------------------------------------------------------

# Thresholds for regression detection.
REGRESSION_RULES = [
    # (metric_key, direction, threshold)  direction: "down" or "up"
    ("system_fps",    "down", 0.10),   # fps dropped more than 10 %
    ("heap_free_kb",  "down", 10.0),   # heap_free dropped more than 10 KB (absolute)
    ("frag_pct",      "up",   10.0),   # fragmentation rose more than 10 pp (absolute)
]


def compare_to_baseline(run_steps: list, scenario_name: str, device: str,
                         baseline: dict) -> list:
    """
    Compare measured step metrics against baseline.
    Returns a list of regression dicts {"step", "metric", "baseline", "current", "delta"}.
    """
    regressions = []
    for entry in run_steps:
        step_name = entry["step"]
        key = _baseline_key(scenario_name, step_name, device)
        b = baseline.get(key)
        if b is None:
            continue
        m = entry.get("metrics", {})
        for metric, direction, threshold in REGRESSION_RULES:
            bval = b.get(metric)
            cval = m.get(metric)
            if bval is None or cval is None:
                continue
            if direction == "down":
                if isinstance(threshold, float) and threshold < 1.0:
                    # percentage threshold
                    delta = (bval - cval) / bval if bval else 0
                    if delta > threshold:
                        regressions.append({
                            "step": step_name, "metric": metric,
                            "baseline": bval, "current": cval,
                            "delta": f"-{delta*100:.1f}%",
                        })
                else:
                    # absolute threshold
                    if bval - cval > threshold:
                        regressions.append({
                            "step": step_name, "metric": metric,
                            "baseline": bval, "current": cval,
                            "delta": f"-{bval - cval:.1f}",
                        })
            elif direction == "up":
                if cval - bval > threshold:
                    regressions.append({
                        "step": step_name, "metric": metric,
                        "baseline": bval, "current": cval,
                        "delta": f"+{cval - bval:.1f}",
                    })
    return regressions

# ---------------------------------------------------------------------------
# Run one scenario
# ---------------------------------------------------------------------------

def run_scenario(client: Client, scenario: dict, settle_s: float,
                 verbose: bool = True) -> tuple:
    """
    Execute all steps; collect metrics after "measure": true steps.
    Returns (step_results, device_str) where step_results is a list of
    {"step": name, "ok": bool, "metrics": {...}} dicts.
    """
    sys_data = client.system()
    device = (sys_data.get("chip_model") or sys_data.get("platform_version", "PC")).strip()
    firmware = sys_data.get("firmware_version", "?")
    if verbose:
        print(f"  device: {device}  firmware: {firmware}")

    step_results = []
    for step in scenario.get("steps", []):
        name = step.get("name", "?")
        if verbose:
            print(f"  step: {name} ({step.get('op')} {step.get('id', '')} {step.get('type', '')})")

        result = execute_step(client, step)
        if not result.get("ok"):
            print(f"    WARN step '{name}' failed: {result.get('error', result)}")

        entry: dict = {"step": name, "ok": bool(result.get("ok"))}
        if step.get("measure"):
            entry["metrics"] = collect_metrics(client, settle_s)
            if verbose:
                m = entry["metrics"]
                fps_str = f"  fps={m.get('system_fps', '?'):.0f}" if isinstance(m.get('system_fps'), (int, float)) else ""
                heap_str = f"  heap_free={m.get('heap_free_kb', '?'):.1f}KB" if isinstance(m.get('heap_free_kb'), (int, float)) else ""
                alloc_str = f"  max_alloc={m.get('max_alloc_kb', '?'):.1f}KB" if isinstance(m.get('max_alloc_kb'), (int, float)) else ""
                frag_str = f"  frag={m.get('frag_pct', '?'):.0f}%" if isinstance(m.get('frag_pct'), (int, float)) else ""
                print(f"    measured:{fps_str}{heap_str}{alloc_str}{frag_str}")
        step_results.append(entry)

    return step_results, device, firmware

# ---------------------------------------------------------------------------
# Results persistence
# ---------------------------------------------------------------------------

def append_results(scenario_name: str, device: str, firmware: str,
                   step_results: list) -> None:
    data = _load_json_file(RESULTS_FILE, [])
    run_id = datetime.datetime.utcnow().strftime("%Y-%m-%dT%H:%M:%SZ")
    data.append({
        "run_id":   run_id,
        "scenario": scenario_name,
        "device":   device,
        "firmware": firmware,
        "steps":    step_results,
    })
    # Keep only the most recent MAX_STORED_RUNS entries per scenario/device.
    key = (scenario_name, device)
    kept, trimmed = [], []
    for entry in data:
        if (entry.get("scenario"), entry.get("device")) == key:
            kept.append(entry)
        else:
            trimmed.append(entry)
    if len(kept) > MAX_STORED_RUNS:
        kept = kept[-MAX_STORED_RUNS:]
    _save_json_file(RESULTS_FILE, trimmed + kept)


def update_baseline(scenario_name: str, device: str, step_results: list) -> None:
    baseline = _load_json_file(BASELINE_FILE, {})
    for entry in step_results:
        if "metrics" not in entry:
            continue
        key = _baseline_key(scenario_name, entry["step"], device)
        baseline[key] = entry["metrics"]
    _save_json_file(BASELINE_FILE, baseline)
    print(f"  baseline updated for scenario '{scenario_name}' on '{device}'")

# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------

def main() -> int:
    parser = argparse.ArgumentParser(description="projectMM scenario runner")
    parser.add_argument("--host",             default="localhost")
    parser.add_argument("--port",             type=int, default=80)
    parser.add_argument("--scenario",         default=None,
                        help="Scenario name or path (default: all scenarios)")
    parser.add_argument("--settle",           type=float, default=1.5,
                        help="Seconds to wait after a measure step (default: 1.5)")
    parser.add_argument("--compare-baseline", action="store_true")
    parser.add_argument("--update-baseline",  action="store_true")
    parser.add_argument("--no-cleanup",       action="store_true",
                        help="Skip deleting non-infra modules before each scenario")
    parser.add_argument("--list",             action="store_true",
                        help="List available scenario files and exit")
    args = parser.parse_args()

    if args.list:
        files = list_scenarios()
        if not files:
            print(f"No scenario files found in {SCENARIOS_DIR}")
        for f in files:
            print(f"  {f}")
        return 0

    client = Client(args.host, args.port)

    # Determine which scenario files to run.
    if args.scenario:
        try:
            paths = [find_scenario(args.scenario)]
        except FileNotFoundError as e:
            print(f"ERROR: {e}")
            return 1
    else:
        paths = [os.path.join(SCENARIOS_DIR, f) for f in list_scenarios()]

    if not paths:
        print(f"No scenario files found in {SCENARIOS_DIR}")
        return 1

    baseline = _load_json_file(BASELINE_FILE, {})
    all_regressions = []
    exit_code = 0

    for path in paths:
        scenario = load_scenario(path)
        name = scenario.get("name", os.path.splitext(os.path.basename(path))[0])
        desc = scenario.get("description", "")
        print(f"\n--- scenario: {name} ---")
        if desc:
            print(f"  {desc}")

        if not args.no_cleanup:
            client.delete_all_non_infra()

        step_results, device, firmware = run_scenario(
            client, scenario, args.settle, verbose=True)

        append_results(name, device, firmware, step_results)

        if args.update_baseline:
            update_baseline(name, device, step_results)

        if args.compare_baseline:
            regressions = compare_to_baseline(step_results, name, device, baseline)
            if regressions:
                print(f"  REGRESSIONS ({len(regressions)}):")
                for r in regressions:
                    print(f"    {r['step']} / {r['metric']}: "
                          f"baseline={r['baseline']} current={r['current']} delta={r['delta']}")
                all_regressions.extend(regressions)
            else:
                print("  no regressions vs baseline")

    if all_regressions:
        print(f"\nFAIL: {len(all_regressions)} regression(s) detected")
        exit_code = 1
    else:
        print(f"\nOK: {len(paths)} scenario(s) completed")

    return exit_code


if __name__ == "__main__":
    sys.exit(main())
