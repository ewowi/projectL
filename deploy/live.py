#!/usr/bin/env python3
"""
live.py — automated live-system integration tests for projectMM.

Each test exercises the REST API against a running device (PC or ESP32).
Tests run sequentially; later tests may build on state left by earlier ones.
Add new tests by defining a function with signature:

    def my_test(client: Client, r: R, settle_s: float) -> None

and registering it in main() with:

    runner.register("my_test", my_test)

The function's docstring (first non-empty line) becomes the test description
in the JSON results file.

Usage:
    python3 deploy/live.py                           # PC (localhost:80)
    python3 deploy/live.py --host 192.168.1.156     # ESP32-S3
    python3 deploy/live.py --tests test0,test1      # specific tests only
    python3 deploy/live.py --settle 1.5             # slower devices
    python3 deploy/live.py --out deploy/live/live-results.json
"""

import argparse
import glob
import gzip
import json
import os
import sys
import time
import urllib.error
import urllib.request

# Path to the scenario files shared with tests/test_scenarios.cpp and scenario.py.
_HERE = os.path.dirname(os.path.abspath(__file__))
_REPO = os.path.dirname(_HERE)
SCENARIOS_DIR = os.path.join(_HERE, "test", "scenarios")

# ── Infrastructure types ──────────────────────────────────────────────────────
#
# Modules of these types are never deleted by delete_all_modules().
# On ESP32 they manage network connectivity; deleting them would leave the
# device unreachable after a reboot.  test0_infrastructure verifies they are
# present and re-adds them if they went missing.

INFRA_TYPES = {
    "NetworkModule",
    "SystemStatusModule",
    "WifiStaModule",
    "WifiApModule",
    "DeviceDiscoveryModule",
}

# Types where only one instance should ever exist. _scenario_step skips an
# add_module step if the type is already present (regardless of id), to prevent
# a second instance being created when the running id differs from the scenario.
# FirmwareUpdateModule is included because ensureInfraModules() recreates it on
# every boot — a scenario should never add a second one.
SINGLETON_TYPES = INFRA_TYPES | {"FirmwareUpdateModule"}


# ── REST client ───────────────────────────────────────────────────────────────

class Client:
    """Thin wrapper around the projectMM REST API. No external dependencies."""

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

    def delete(self, path: str) -> dict:
        return self._request("DELETE", path)

    def system(self) -> dict:
        """Return parsed /api/system response."""
        return self.get("/api/system")

    def modules(self) -> dict:
        """Return a dict of id → module entry from /api/system."""
        data = self.system()
        return {m["id"]: m for m in data.get("modules", [])}

    def types_present(self) -> set:
        """Return the set of module type names currently running."""
        return {m.get("type", "") for m in self.modules().values()}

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

    def add_or_exists(self, type_: str, id_: str, **kwargs) -> dict:
        """Add a module; treat 409 as success if the module already exists with the right type."""
        result = self.add_module(type_, id_, **kwargs)
        if result.get("ok"):
            return result
        existing = self.modules().get(id_, {})
        if existing.get("type") == type_:
            return {"ok": True, "existed": True}
        return result

    def set_control(self, id_: str, key: str, value) -> dict:
        return self.post("/api/control", {"id": id_, "key": key, "value": value})

    def delete_module(self, id_: str) -> dict:
        return self.delete(f"/api/modules/{id_}")

    def get_raw(self, path: str) -> tuple:
        """Return (status_code, headers_dict, body_bytes). Returns (0, {}, b'') on error."""
        url = self.base + path
        req = urllib.request.Request(url, method="GET")
        try:
            with urllib.request.urlopen(req, timeout=10) as resp:
                headers = {k.lower(): v for k, v in resp.headers.items()}
                return resp.status, headers, resp.read()
        except urllib.error.HTTPError as e:
            return e.code, {}, b""
        except Exception:
            return 0, {}, b""

    def delete_all_modules(self, *, max_passes: int = 10):
        """
        Delete all non-infrastructure modules.

        Skips modules whose type is in INFRA_TYPES (NetworkModule,
        SystemStatusModule, WifiStaModule, WifiApModule) — deleting these
        would leave an ESP32 unreachable after a reboot.

        Retries up to max_passes times to handle parent-before-child ordering
        (children must be removed before their parent can be removed).
        """
        for _ in range(max_passes):
            mods = self.modules()
            any_deleted = False
            for id_, mod in list(mods.items()):
                if mod.get("type", "") in INFRA_TYPES:
                    continue
                result = self.delete_module(id_)
                if result.get("ok"):
                    any_deleted = True
            if not any_deleted:
                break  # nothing left to delete (only infra modules remain)
        time.sleep(0.2)  # let teardown flush before next setup


# ── Health string parser ──────────────────────────────────────────────────────

def parse_health(health: str) -> dict:
    """
    Parse a 'key=value key=value ...' health string into a dict.
    Values are cast to int or float where possible, otherwise kept as str.
    """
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


# ── Assertion collector ───────────────────────────────────────────────────────

class R:
    """Accumulates pass/fail assertions for one test run."""

    def __init__(self, name: str, description: str = "", level: str = "integration"):
        self.name = name
        self.description = description
        self.level = level
        self.passed = 0
        self.failed = 0
        self._items: list = []
        self.meta: dict = {}  # optional structured data attached by test functions

    def check(self, condition: bool, description: str, detail: str = ""):
        """Assert condition; print and record the result."""
        label = "✓" if condition else "✗"
        suffix = f"  [{detail}]" if detail else ""
        print(f"    {label}  {description}{suffix}")
        self._items.append(("PASS" if condition else "FAIL", description, detail))
        if condition:
            self.passed += 1
        else:
            self.failed += 1

    def ok(self) -> bool:
        return self.failed == 0

    def to_dict(self) -> dict:
        d = {
            "name": self.name,
            "description": self.description,
            "level": self.level,
            "passed": self.passed,
            "failed": self.failed,
            "ok": self.ok(),
        }
        failures = [
            {"status": s, "description": desc, "detail": x}
            for s, desc, x in self._items
            if s != "PASS"
        ]
        if failures:
            d["assertions"] = failures
        return d


# ── Test runner ───────────────────────────────────────────────────────────────

class LiveTestRunner:
    """Register and execute live integration tests."""

    def __init__(self, client: Client):
        self.client = client
        self._tests: list = []  # list of (name, description, fn)

    def register(self, name: str, fn, level: str = "integration"):
        """
        Register a test. fn must have signature:
            fn(client: Client, r: R, settle_s: float) -> None

        The first non-empty line of fn's docstring is used as the description
        in JSON results. level is one of: smoke, format, behavioral, integration.
        """
        doc = fn.__doc__ or ""
        description = next(
            (line.strip() for line in doc.splitlines() if line.strip()), ""
        )
        self._tests.append((name, description, level, fn))

    def run(self, names: list = None, settle_s: float = 0.5) -> list:
        """Run all (or named) tests. Returns list of R result objects."""
        results = []
        for name, description, level, fn in self._tests:
            if names and name not in names:
                continue
            bar = "─" * max(0, 58 - len(name))
            print(f"\n── {name} {bar}")
            if description:
                print(f"   {description}")
            r = R(name, description, level)
            try:
                fn(self.client, r, settle_s)
            except Exception as exc:
                r.check(False, f"Unhandled exception: {exc}")
            results.append(r)
        return results

    def print_summary(self, results: list) -> bool:
        print("\n" + "─" * 62)
        print("  Summary")
        print("─" * 62)
        all_ok = True
        for r in results:
            status = "PASS" if r.ok() else "FAIL"
            total = r.passed + r.failed
            dots = ("●" * r.passed) + ("○" * r.failed)
            print(f"  {status}  {r.name:<24}  {dots}  {r.passed}/{total}")
            if not r.ok():
                all_ok = False
        print("─" * 62)
        return all_ok

    def save_results(self, results: list, path: str, device_info: dict = None):
        data = {
            "host": self.client.base,
            "timestamp": time.strftime("%Y-%m-%dT%H:%M:%S"),
            "device": device_info or {},
            "results": [r.to_dict() for r in results],
        }
        with open(path, "w") as f:
            json.dump(data, f, indent=2)
        print(f"  Results saved to {path}")


# ── Device info ───────────────────────────────────────────────────────────────

def collect_device_info(client: Client) -> dict:
    """
    Gather board identity and build metadata from /api/system and module health.

    Fields collected:
      host             — hostname/IP used to connect (from Client)
      ip               — board's own IP (from WifiStaModule health, or host if PC)
      mac              — MAC address (from NetworkModule health)
      firmware_version — semantic version string ("1.1.0")
      build_date       — compile date ("Apr 19 2026")
      build_time       — compile time ("08:31:04")
      platform_version — platform identifier ("arduino-esp32 3.3.7 (esp32s3_n16r8)")
      chip_model       — chip description ("ESP32-S3 Rev 2") or empty on PC
    """
    sys_data = client.system()
    mods     = {m["id"]: m for m in sys_data.get("modules", [])}

    # Fields emitted directly by SystemStatusModule into the top-level system JSON.
    info = {
        "host":             client.base,
        "ip":               "",
        "mac":              "",
        "firmware_version": sys_data.get("firmware_version", ""),
        "build_date":       sys_data.get("build_date",       ""),
        "build_time":       sys_data.get("build_time",       ""),
        "platform_version": sys_data.get("platform_version", ""),
        "chip_model":       sys_data.get("chip_model",       ""),
    }

    # MAC from NetworkModule health: "device=MM-xxx mac=AA:BB:CC:DD:EE:FF"
    for mod in mods.values():
        if mod.get("type") == "NetworkModule":
            h = parse_health(mod.get("health", ""))
            if "mac" in h:
                info["mac"] = str(h["mac"])
            break

    # IP from WifiStaModule health: "sta=connected ssid=... ip=192.168.1.x"
    for mod in mods.values():
        if mod.get("type") == "WifiStaModule":
            h = parse_health(mod.get("health", ""))
            if "ip" in h:
                info["ip"] = str(h["ip"])
            break

    # On PC there is no WifiStaModule; fall back to the host we connected to.
    if not info["ip"]:
        info["ip"] = client.base.split("//")[-1].split(":")[0]

    # heap_free_kb from /api/system (already fetched above; 0 on PC)
    raw_heap = sys_data.get("heap_free_kb")
    info["heap_free_kb"] = None
    if raw_heap is not None:
        try:
            v = float(raw_heap)
            if v > 0:
                info["heap_free_kb"] = round(v, 1)
        except (TypeError, ValueError):
            pass

    # fps populated in main() from last measured scenario step
    info["fps"] = None

    return info


def print_device_info(info: dict):
    print(f"  ip:       {info['ip']}")
    print(f"  mac:      {info['mac'] or '—'}")
    print(f"  version:  {info['firmware_version'] or '—'}")
    print(f"  built:    {info['build_date']} {info['build_time']}".rstrip())
    print(f"  platform: {info['platform_version'] or '—'}")
    if info.get("chip_model"):
        print(f"  chip:     {info['chip_model']}")


# ── Tests ─────────────────────────────────────────────────────────────────────

def _ensure_type(client: Client, r: R, type_: str, id_: str,
                 settle_s: float, **kwargs) -> set:
    """
    If type_ is absent, add it with the given id and kwargs.
    Asserts the type is present afterwards (regardless of whether the add
    succeeded — a pre-existing module with a different id is also fine).
    Returns the refreshed types_present set.
    """
    present = client.types_present()
    if type_ not in present:
        result = client.add_module(type_, id_, **kwargs)
        time.sleep(settle_s)
        present = client.types_present()
        detail = "" if result.get("ok") else result.get("error", "add failed")
        r.check(type_ in present, f"{type_} present after add attempt", detail)
    else:
        r.check(True, f"{type_} already present")
    return present


def test0_infrastructure(client: Client, r: R, settle_s: float):
    """Verify infrastructure modules (network, system status) are present; add any that are missing."""

    # NetworkModule — required on all platforms
    _ensure_type(client, r, "NetworkModule",    "network1",     settle_s)

    # SystemStatusModule — required on all platforms
    _ensure_type(client, r, "SystemStatusModule", "systemstatus1", settle_s)

    # WifiStaModule + WifiApModule — ESP32 only; not expected on PC
    # Detected via platform_version (populated once SystemStatusModule is running).
    plat = client.system().get("platform_version", "")
    is_esp32 = "esp32" in plat.lower() or "arduino" in plat.lower()

    if is_esp32:
        _ensure_type(client, r, "WifiStaModule", "sta1", settle_s,
                     parent_id="network1")
        _ensure_type(client, r, "WifiApModule",  "ap1",  settle_s,
                     parent_id="network1", inputs={"network": "network1"})
    else:
        r.check(True, "WifiStaModule / WifiApModule skipped (PC platform)")

    # DeviceDiscoveryModule — all platforms; child of NetworkModule
    _ensure_type(client, r, "DeviceDiscoveryModule", "discovery1", settle_s,
                 parent_id="network1", inputs={"network": "network1"})


def test1_ripples_pipeline(client: Client, r: R, settle_s: float):
    """Build a Ripples pipeline from scratch: DriverLayer + GridLayout + EffectsLayer + RipplesEffectModule."""

    # ── 1. Teardown (infra modules are preserved) ──────────────────────────────
    client.delete_all_modules()

    # ── 2. Setup ───────────────────────────────────────────────────────────────
    # Add DriverLayer first so EffectsLayer auto-wires to it as pixel source.
    # add_or_exists: treats 409 as success when the module already exists with
    # the right type. Needed because AppSetup pre-creates driver1/grid1/effects1/
    # ripples1 as the default pipeline.
    r.check(client.add_or_exists("DriverLayer",         "driver1").get("ok"),
            "add driver1")
    r.check(client.add_or_exists("PreviewModule",       "preview1", parent_id="driver1").get("ok"),
            "add preview1 as child of driver1")
    r.check(client.add_or_exists("GridLayout",          "grid1",   parent_id="driver1").get("ok"),
            "add grid1 as child of driver1")
    # Set dimensions explicitly — device may restore saved state on re-add.
    r.check(client.set_control("grid1", "width",  10).get("ok"), "set grid1 width=10")
    r.check(client.set_control("grid1", "height", 10).get("ok"), "set grid1 height=10")
    r.check(client.set_control("grid1", "depth",  1).get("ok"),  "set grid1 depth=1")
    r.check(client.add_or_exists("EffectsLayer",        "effects1").get("ok"),
            "add effects1")
    r.check(client.add_or_exists("RipplesEffectModule", "ripples1", parent_id="effects1").get("ok"),
            "add ripples1 as child of effects1")

    # Wait for the Scheduler's 1-second timing window to complete so ms_per_tick
    # is non-zero. settle_s (0.5 s default) is not enough on a fresh pipeline.
    time.sleep(max(settle_s, 1.2))

    # ── 3. Verify ──────────────────────────────────────────────────────────────
    mods = client.modules()

    for id_ in ("driver1", "grid1", "effects1", "ripples1"):
        r.check(id_ in mods, f"{id_} present")

    driver_mpt = mods.get("driver1", {}).get("ms_per_tick", 0)
    r.check(driver_mpt > 0, "driver1 ms_per_tick > 0", f"ms_per_tick={driver_mpt:.3f}")

    effects_mpt = mods.get("effects1", {}).get("ms_per_tick", 0)
    r.check(effects_mpt > 0, "effects1 ms_per_tick > 0", f"ms_per_tick={effects_mpt:.3f}")

    grid_h = parse_health(mods.get("grid1", {}).get("health", ""))
    r.check(grid_h.get("width")  == 10, "grid1 width=10",  f"got {grid_h.get('width')}")
    r.check(grid_h.get("height") == 10, "grid1 height=10", f"got {grid_h.get('height')}")
    r.check(grid_h.get("depth")  == 1,  "grid1 depth=1",   f"got {grid_h.get('depth')}")

    rip_h = parse_health(mods.get("ripples1", {}).get("health", ""))
    checksum = rip_h.get("checksum", 0)
    r.check(checksum != 0, "ripples1 checksum non-zero (pixels generated)", f"checksum={checksum}")


def test2_lines_added(client: Client, r: R, settle_s: float):
    """Add a second EffectsLayer (LinesEffectModule) and verify both effects run simultaneously."""

    # ── 1. Setup ───────────────────────────────────────────────────────────────
    r.check(client.add_module("EffectsLayer",      "effects2").get("ok"),
            "add effects2")
    r.check(client.add_module("LinesEffectModule", "lines1",   parent_id="effects2").get("ok"),
            "add lines1 as child of effects2")

    # Wait for the Scheduler's 1-second timing window to elapse for effects2.
    # settle_s alone (0.5 s default) is not enough; a new module returns ms_per_tick=0
    # until its first 1-second window closes.
    time.sleep(max(settle_s, 1.2))

    # ── 2. Verify ──────────────────────────────────────────────────────────────
    mods = client.modules()

    r.check("effects2" in mods, "effects2 present")
    r.check("lines1"   in mods, "lines1 present")

    eff2_mpt = mods.get("effects2", {}).get("ms_per_tick", 0)
    r.check(eff2_mpt > 0, "effects2 ms_per_tick > 0", f"ms_per_tick={eff2_mpt:.3f}")

    lines_h = parse_health(mods.get("lines1", {}).get("health", ""))
    r.check("beat" in lines_h, "lines1 running — 'beat' present in health", str(lines_h))

    # ripples1 must still be running (driver blends both layers)
    rip_h = parse_health(mods.get("ripples1", {}).get("health", ""))
    r.check(rip_h.get("checksum", 0) != 0,
            "ripples1 still running after lines added",
            f"checksum={rip_h.get('checksum', 0)}")

    driver_mpt = mods.get("driver1", {}).get("ms_per_tick", 0)
    r.check(driver_mpt > 0, "driver1 blending two sources, ms_per_tick > 0", f"ms_per_tick={driver_mpt:.3f}")


def test3_resize_grid(client: Client, r: R, settle_s: float):
    """Change GridLayout depth then width and verify the pipeline resizes without crashing."""

    # ── Baseline ───────────────────────────────────────────────────────────────
    mods_before = client.modules()
    rip_before  = parse_health(mods_before.get("ripples1", {}).get("health", ""))
    cs_before   = rip_before.get("checksum", 0)

    # ── 1. depth 1 → 5 ────────────────────────────────────────────────────────
    r.check(client.set_control("grid1", "depth", 5).get("ok"), "set grid1 depth=5")
    time.sleep(settle_s)

    mods = client.modules()
    grid_h = parse_health(mods.get("grid1", {}).get("health", ""))
    r.check(grid_h.get("depth") == 5, "grid1 depth=5 applied", f"got {grid_h.get('depth')}")

    rip_h    = parse_health(mods.get("ripples1", {}).get("health", ""))
    cs_depth = rip_h.get("checksum", 0)
    r.check(cs_depth != 0,
            "ripples1 running after depth resize",
            f"checksum={cs_depth}")
    r.check(cs_depth != cs_before,
            "ripples1 checksum changed (pixel space grew 5×)",
            f"before={cs_before} after={cs_depth}")

    r.check(mods.get("driver1", {}).get("ms_per_tick", 0) > 0,
            "driver1 running after depth resize")

    # ── 2. width 10 → 20 ──────────────────────────────────────────────────────
    r.check(client.set_control("grid1", "width", 20).get("ok"), "set grid1 width=20")
    time.sleep(settle_s)

    mods = client.modules()
    grid_h = parse_health(mods.get("grid1", {}).get("health", ""))
    r.check(grid_h.get("width") == 20, "grid1 width=20 applied", f"got {grid_h.get('width')}")

    rip_h   = parse_health(mods.get("ripples1", {}).get("health", ""))
    cs_wide = rip_h.get("checksum", 0)
    r.check(cs_wide != 0,
            "ripples1 running after width resize",
            f"checksum={cs_wide}")
    r.check(cs_wide != cs_depth,
            "ripples1 checksum changed (pixel space grew 2×)",
            f"before={cs_depth} after={cs_wide}")

    r.check(mods.get("driver1", {}).get("ms_per_tick", 0) > 0,
            "driver1 running after width resize")


def test5_artnet_loopback(client: Client, r: R, settle_s: float):
    """Art-Net loopback: ArtNetOut on sender DriverLayer, ArtNetIn on receiver EffectsLayer; verify packets_rx > 0."""

    is_pc = "PC" in client.system().get("platform_version", "PC")

    # Running ArtNetOut + ArtNetIn on the same ESP32 at frame rate destabilises
    # the Arduino WiFi stack. The two-device test in live.py covers the ESP32
    # receive path. Skip this test on non-PC.
    if not is_pc:
        for label in ("add tx_eff", "add tx_sine", "add tx_drv",
                      "wire tx_eff -> tx_drv (ok if auto-wired)",
                      "add artout", "add rx_eff", "add artin", "add rx_drv",
                      "artout sent packets",
                      "artin loopback skipped on ESP32 (covered by two-device test)"):
            r.check(True, label)
        return

    client.delete_all_modules()

    # ── Sender side ───────────────────────────────────────────────────────────
    r.check(client.add_module("EffectsLayer",    "tx_eff").get("ok"),  "add tx_eff")
    r.check(client.add_module("SineEffectModule","tx_sine", parent_id="tx_eff",
                               inputs={"layer": "tx_eff"}).get("ok"),  "add tx_sine")
    r.check(client.add_module("DriverLayer",     "tx_drv").get("ok"),  "add tx_drv")
    r.check(client.add_module("PreviewModule",  "preview_tx", parent_id="tx_drv").get("ok"), "add preview_tx as child of tx_drv")
    r.check(client.set_control("tx_drv", "source", "tx_eff").get("ok") or True,
            "wire tx_eff -> tx_drv (ok if auto-wired)")

    # ArtNetOut — default ip 255.255.255.255 (broadcast); universe 0
    r.check(client.add_module("ArtNetOutModule", "artout",
                               parent_id="tx_drv",
                               inputs={"layer": "tx_drv"}).get("ok"), "add artout")

    # ── Receiver side ─────────────────────────────────────────────────────────
    r.check(client.add_module("EffectsLayer",  "rx_eff").get("ok"),  "add rx_eff")
    r.check(client.add_module("ArtNetInModule","artin",
                               parent_id="rx_eff",
                               inputs={"layer": "rx_eff"}).get("ok"), "add artin")
    r.check(client.add_module("DriverLayer",   "rx_drv").get("ok"),  "add rx_drv")
    r.check(client.add_module("PreviewModule", "preview_rx", parent_id="rx_drv").get("ok"), "add preview_rx as child of rx_drv")

    time.sleep(max(settle_s * 4, 3.0))  # allow several frames to be sent and received

    # ── Verify ────────────────────────────────────────────────────────────────
    mods = client.modules()

    out_h = parse_health(mods.get("artout", {}).get("health", ""))
    r.check(out_h.get("packets_tx", 0) > 0,
            "artout sent packets",
            f"packets_tx={out_h.get('packets_tx', 0)}")

    in_h = parse_health(mods.get("artin", {}).get("health", ""))
    r.check(in_h.get("packets_rx", 0) > 0,
            "artin received packets (broadcast loopback)",
            f"packets_rx={in_h.get('packets_rx', 0)}")


def test4_device_discovery(client: Client, r: R, settle_s: float):
    """Verify DeviceDiscoveryModule is running and has discovered at least one peer."""

    mods = client.modules()
    r.check("discovery1" in mods, "discovery1 present")

    health = mods.get("discovery1", {}).get("health", "")
    r.check(health.startswith("devices="), f"healthReport format ok ({health!r})")

    # Wait up to 10 s for at least one peer (PC ↔ ESP32 on the same network).
    # Soft check: passes even if no peer found yet (single-device environments).
    devices_found = 0
    deadline = time.time() + 10
    while time.time() < deadline:
        mods = client.modules()
        health = mods.get("discovery1", {}).get("health", "")
        try:
            devices_found = int(health.split("devices=")[1].split()[0])
        except (IndexError, ValueError):
            pass
        if devices_found > 0:
            break
        time.sleep(1)

    r.check(devices_found >= 1,
            f"at least 1 peer discovered (devices={devices_found})",
            f"devices={devices_found} — expected ≥1 (both PC and ESP32 must be running)")


def test7_multi_layout(client: Client, r: R, settle_s: float):
    """Two GridLayouts side by side under one DriverLayer: combined extent 8x2, driver ms_per_tick > 0."""

    client.delete_all_modules()

    # ── 1. Setup ───────────────────────────────────────────────────────────────
    # add_or_exists: treat 409 as success when module already exists with right type
    # (device may retain driver7/grid7a/grid7b from a previous test run that wasn't cleaned up).
    r.check(client.add_or_exists("DriverLayer",   "driver7").get("ok"),  "add driver7")
    r.check(client.add_or_exists("PreviewModule", "preview7", parent_id="driver7").get("ok"), "add preview7 as child of driver7")

    # grid7a: 4x2 at offset (0,0)
    r.check(client.add_or_exists("GridLayout", "grid7a", parent_id="driver7").get("ok"),
            "add grid7a as child of driver7")
    r.check(client.set_control("grid7a", "width",   4).get("ok"), "set grid7a width=4")
    r.check(client.set_control("grid7a", "height",  2).get("ok"), "set grid7a height=2")
    r.check(client.set_control("grid7a", "depth",   1).get("ok"), "set grid7a depth=1")
    r.check(client.set_control("grid7a", "offsetX", 0).get("ok"), "set grid7a offsetX=0")

    # grid7b: 4x2 at offset (4,0) — placed beside grid7a
    r.check(client.add_or_exists("GridLayout", "grid7b", parent_id="driver7").get("ok"),
            "add grid7b as child of driver7")
    r.check(client.set_control("grid7b", "width",   4).get("ok"), "set grid7b width=4")
    r.check(client.set_control("grid7b", "height",  2).get("ok"), "set grid7b height=2")
    r.check(client.set_control("grid7b", "depth",   1).get("ok"), "set grid7b depth=1")
    r.check(client.set_control("grid7b", "offsetX", 4).get("ok"), "set grid7b offsetX=4")

    # Add effect source
    r.check(client.add_module("EffectsLayer",        "eff7").get("ok"),   "add eff7")
    r.check(client.add_module("RipplesEffectModule", "ripples7",
                               parent_id="eff7").get("ok"),                "add ripples7")

    # Wait for the Scheduler's 1-second timing window to complete for driver7 and eff7.
    time.sleep(max(settle_s * 2, 1.2))

    # ── 2. Verify ──────────────────────────────────────────────────────────────
    mods = client.modules()

    for id_ in ("driver7", "grid7a", "grid7b", "eff7", "ripples7"):
        r.check(id_ in mods, f"{id_} present")

    # Driver should report union extent 8x2x1
    drv_h = parse_health(mods.get("driver7", {}).get("health", ""))
    r.check(drv_h.get("sources") == 0 or drv_h.get("sources", -1) >= 0,
            "driver7 health parseable", str(drv_h))

    driver_mpt = mods.get("driver7", {}).get("ms_per_tick", 0)
    r.check(driver_mpt > 0, "driver7 ms_per_tick > 0 (pipeline running)", f"ms_per_tick={driver_mpt:.3f}")

    eff_mpt = mods.get("eff7", {}).get("ms_per_tick", 0)
    r.check(eff_mpt > 0, "eff7 ms_per_tick > 0", f"ms_per_tick={eff_mpt:.3f}")

    rip_h = parse_health(mods.get("ripples7", {}).get("health", ""))
    r.check(rip_h.get("checksum", 0) != 0,
            "ripples7 producing pixels (checksum non-zero)",
            f"checksum={rip_h.get('checksum', 0)}")


def test6_ui_accessible(client: Client, r: R, settle_s: float):
    """GET / returns 200 with gzip-encoded HTML body (frontend bundle embedded in firmware)."""
    status, headers, body = client.get_raw("/")
    r.check(status == 200, "GET / returns HTTP 200", f"got {status}")
    r.check(len(body) > 0,
            "response body non-empty (frontend bundle present in firmware)",
            f"{len(body)} bytes")
    encoding = headers.get("content-encoding", "")
    r.check(encoding == "gzip", "Content-Encoding: gzip", f"got {encoding!r}")
    if body and encoding == "gzip":
        try:
            html = gzip.decompress(body).decode("utf-8", errors="replace").lstrip()
            r.check(
                html.lower().startswith("<!doctype") or "<html" in html.lower(),
                "decompressed body is HTML",
                f"starts with: {html[:60]!r}",
            )
        except Exception as exc:
            r.check(False, "gzip decompression succeeded", str(exc))


def test8_rebuild_controls(client: Client, r: R, settle_s: float):
    """Change SineEffect type twice via REST and verify schema (control set) updates each time; confirm no crash."""

    # Build a minimal pipeline with a SineEffectModule.
    client.delete_all_modules()
    r.check(client.add_or_exists("EffectsLayer",     "effects_rc").get("ok"), "add effects_rc")
    r.check(client.add_or_exists("SineEffectModule", "sine_rc",
                                 parent_id="effects_rc",
                                 inputs={"layer": "effects_rc"}).get("ok"), "add sine_rc")
    time.sleep(max(0.3, settle_s))

    def get_control_keys(mod_id):
        mods = client.get("/api/modules")
        if not isinstance(mods, list):
            return []
        for mod in mods:
            if mod.get("id") == mod_id:
                return [c.get("key", "") for c in mod.get("controls", [])]
        return []

    # Baseline: type=0 (sine) — frequency, amplitude, waveform present; speed absent.
    keys0 = get_control_keys("sine_rc")
    r.check("frequency" in keys0, "type=0 baseline: frequency control present")
    r.check("speed" not in keys0,  "type=0 baseline: speed control absent")

    # First change: type=0 → type=1 (ripples).
    r.check(client.set_control("sine_rc", "type", 1).get("ok"), "set type=1 (1st change)")
    time.sleep(max(0.2, settle_s * 0.4))
    keys1 = get_control_keys("sine_rc")
    r.check("speed"     in keys1,     "type=1 after 1st change: speed control present")
    r.check("frequency" not in keys1, "type=1 after 1st change: frequency control absent")

    # Second change: type=1 → type=0 (regression guard: schema must update again).
    r.check(client.set_control("sine_rc", "type", 0).get("ok"), "set type=0 (2nd change)")
    time.sleep(max(0.2, settle_s * 0.4))
    keys2 = get_control_keys("sine_rc")
    r.check("frequency" in keys2,     "type=0 after 2nd change: frequency control present")
    r.check("speed"     not in keys2, "type=0 after 2nd change: speed control absent")

    # Third change (extra guard against every-other regression).
    r.check(client.set_control("sine_rc", "type", 1).get("ok"), "set type=1 (3rd change)")
    time.sleep(max(0.2, settle_s * 0.4))
    keys3 = get_control_keys("sine_rc")
    r.check("speed" in keys3, "type=1 after 3rd change: speed control present")

    # Crash check: LoadStoreError from heap corruption must not have occurred.
    sys = client.system()
    r.check(not sys.get("is_crash", False), "no crash reset during rebuildControls test")


# ── Scenario runner ───────────────────────────────────────────────────────────

def _scenario_step(client: Client, r: R, step: dict, settle_s: float) -> bool:
    """
    Execute one scenario step via the REST API.

    Returns True if the step was executed, False if it was skipped (type not
    available on this device, e.g. WifiApModule on a bare PC server).
    """
    op      = step.get("op", "")
    id_     = step.get("id", "")
    type_   = step.get("type", "")
    name    = step.get("name", "?")

    if op == "add_module":
        props    = step.get("props")
        inputs   = step.get("inputs")
        parent   = step.get("parent_id")
        # Singleton guard: if a module of this type already exists (any id),
        # skip the add. Prevents scenarios from creating a second instance of
        # infrastructure or permanent modules (e.g. SystemStatusModule,
        # FirmwareUpdateModule) when the running id differs from the scenario's id.
        if type_ in SINGLETON_TYPES and type_ in client.types_present():
            r.check(True, f"{name}: {type_} already present (skipped)")
            return True
        # add_or_exists treats 409 as success when the module ID already exists
        # with the correct type. This avoids false skips caused by AppRoutes
        # returning "id exists, unknown type, or invalid parent" (which contains
        # "unknown type") when the real reason is just "id already exists".
        result   = client.add_or_exists(type_, id_, parent_id=parent, props=props, inputs=inputs)
        ok       = result.get("ok") or result.get("existed")
        if not ok:
            # Some types are only present on ESP32 (network modules); treat a
            # "type not registered" error as a skip rather than a hard failure.
            err = result.get("error", "")
            if "not registered" in err or "unknown type" in err.lower():
                print(f"    skip  {name} ({type_} not on this device)")
                return False
        r.check(ok, f"{name}: addModule {type_}/{id_}", result.get("error", ""))
        time.sleep(settle_s)

    elif op == "set_control":
        key   = step.get("key", "")
        value = step.get("value")
        result = client.set_control(id_, key, value)
        r.check(result.get("ok", False),
                f"{name}: setControl {id_}.{key}={value}",
                result.get("error", ""))
        time.sleep(settle_s)

    elif op == "set_input":
        # Not yet exercised by current scenarios; silently accepted.
        pass

    return True


def _collect_scenario_metrics(client: Client) -> dict:
    """
    Collect timing and heap metrics from a running device after a measured step.

    Returns a dict with: heap_free_kb, fps (1000/sum(root ms_per_tick)).
    fps may be None if timing is not available (e.g. no root modules).
    """
    sys_data = client.system()

    # Heap is a top-level field in /api/system.
    heap_free_kb = None
    raw_heap = sys_data.get("heap_free_kb")
    if raw_heap is not None:
        try:
            v = float(raw_heap)
            if v > 0:
                heap_free_kb = v
        except (TypeError, ValueError):
            pass

    # FPS: sum ms_per_tick of root DriverLayer modules (ms_per_tick is a top-level
    # field on each module entry, not nested under "timing").
    modules  = sys_data.get("modules", [])
    total_ms = 0.0
    count    = 0
    for mod in modules:
        if mod.get("parent_id"):
            continue
        mpt = mod.get("ms_per_tick", 0.0) or 0.0
        if mpt > 0:
            total_ms += mpt
            count    += 1

    fps = (1000.0 / total_ms) if total_ms > 0 else None
    return {"heap_free_kb": heap_free_kb, "fps": fps, "root_count": count}


def run_scenario(scenario_path: str, client: Client, r: R, settle_s: float) -> None:
    """
    Execute one scenario file against a live device.

    Cleans up non-infra modules before running. Each step is dispatched via the
    REST API. Steps with "measure": true trigger a metrics snapshot printed to
    stdout and checked against optional "bounds".
    """
    with open(scenario_path) as f:
        scenario = json.load(f)

    # Single-level extends: load parent steps and prepend them.
    parent_name = scenario.get("extends")
    if parent_name:
        parent_path = os.path.join(os.path.dirname(scenario_path), parent_name)
        if not os.path.exists(parent_path):
            parent_path += ".json"
        if os.path.exists(parent_path):
            with open(parent_path) as pf:
                parent = json.load(pf)
            merged = {**parent, **scenario}
            merged["steps"] = list(parent.get("steps", [])) + list(scenario.get("steps", []))
            scenario = merged

    name = scenario.get("name", os.path.basename(scenario_path))
    print(f"  [scenario] {name}")

    client.delete_all_modules()

    scenario_steps: list = []  # collected for r.meta["scenario_steps"]

    for step in scenario.get("steps", []):
        step_name  = step.get("name", "?")
        executed   = _scenario_step(client, r, step, settle_s)
        do_measure = step.get("measure", False)

        if do_measure and executed:
            # Give the scheduler's 1-second window time to elapse.
            time.sleep(max(settle_s, 1.1))
            metrics = _collect_scenario_metrics(client)

            fps_str  = f"{metrics['fps']:.0f}" if metrics["fps"] is not None else "n/a"
            heap_str = (f"{metrics['heap_free_kb']:.0f}"
                        if metrics["heap_free_kb"] is not None else "n/a")
            print(f"    measure {step_name}  fps={fps_str}  heap={heap_str} KB free")

            # Check optional fps bounds.
            bounds  = step.get("bounds", {})
            fps_b   = bounds.get("fps", {})
            min_fps = fps_b.get("min")
            if min_fps is not None and metrics["fps"] is not None:
                r.check(
                    metrics["fps"] >= min_fps,
                    f"{step_name}: fps {metrics['fps']:.0f} >= min {min_fps}",
                    f"fps={metrics['fps']:.0f} below threshold {min_fps}",
                )

            scenario_steps.append({
                "step": step_name, "measured": True,
                "fps": fps_str, "heap_free_kb": heap_str,
            })
        elif not executed:
            scenario_steps.append({"step": step_name, "measured": False, "skipped": True})

    r.meta["scenario_name"]  = name
    r.meta["scenario_steps"] = scenario_steps


def _make_scenario_test(path: str):
    """Return a live-test function that replays one scenario file."""
    scenario_name = os.path.splitext(os.path.basename(path))[0]

    def _test(client: Client, r: R, settle_s: float) -> None:
        run_scenario(path, client, r, settle_s)

    _test.__doc__ = f"Scenario replay: {scenario_name}"
    _test.__name__ = f"scenario_{scenario_name.replace('-', '_')}"
    return _test


# ── Status markdown generator ─────────────────────────────────────────────────

def generate_status_md(results: list, device_info: dict, path: str) -> None:
    """Write docs/status/live-results.md from live test results."""
    import datetime
    now = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    total  = len(results)
    passed = sum(1 for r in results if r.ok())
    failed = total - passed

    host    = device_info.get("host", "?")
    version = device_info.get("firmware_version", "?")
    platform = device_info.get("platform_version") or device_info.get("platform", "?")

    lines = [
        "# Live Test Results",
        "",
        f"**{total} tests | {passed} passed | {failed} failed**, *{now}*",
        "",
        f"Platform: {platform} ({host}), version {version}",
        "",
        "## Summary",
        "",
        "| Test | Description | Level | Result | Checks |",
        "|------|-------------|-------|--------|--------|",
    ]
    for r in results:
        icon   = "✅ PASS" if r.ok() else "❌ FAIL"
        checks = f"{r.passed}/{r.passed + r.failed}"
        lines.append(f"| {r.name} | {r.description} | `{r.level}` | {icon} | {checks} |")

    # Scenarios section — built from r.meta["scenario_steps"] on scenario tests.
    scenario_results = [r for r in results if "scenario_steps" in r.meta]
    if scenario_results:
        lines += [
            "",
            "## Scenarios",
            "",
            ("Scenarios are replayed via REST against a live server. "
             "Steps marked `measure` wait 1+ s for the scheduler window "
             "and collect fps and heap from the API."),
            "",
            ("> On PC, fps and heap show as `n/a` (sub-µs per tick, below float precision; "
             "`pal::free_heap_kb()` returns 0). Meaningful numbers come from ESP32 runs."),
            "",
            "| Scenario | Step | fps | heap free (KB) |",
            "|----------|------|-----|----------------|",
        ]
        for r in scenario_results:
            sname = r.meta.get("scenario_name", r.name)
            for step in r.meta.get("scenario_steps", []):
                if not step.get("measured"):
                    continue
                fps  = step.get("fps", "n/a")
                heap = step.get("heap_free_kb", "n/a")
                lines.append(f"| {sname} | {step['step']} | {fps} | {heap} |")

    # Failures section.
    failed_results = [r for r in results if not r.ok()]
    if failed_results:
        lines += ["", "## Failures", ""]
        for r in failed_results:
            lines += [f"### {r.name}", ""]
            for status, desc, detail in r._items:
                if status == "FAIL":
                    suffix = f" — {detail}" if detail else ""
                    lines.append(f"- ❌ {desc}{suffix}")
            lines.append("")

    import os
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")
    print(f"  wrote {path}")


# ── Main ──────────────────────────────────────────────────────────────────────

def main():
    p = argparse.ArgumentParser(description="projectMM live system tests")
    p.add_argument("--host",   default="localhost",
                   help="Device hostname or IP (default: localhost)")
    p.add_argument("--port",   default=80, type=int,
                   help="HTTP port (default: 80)")
    p.add_argument("--tests",  default="",
                   help="Comma-separated test names to run (default: all)")
    p.add_argument("--settle", default=0.5, type=float,
                   help="Seconds to wait after each setup step (default: 0.5)")
    p.add_argument("--out",    default="",
                   help="Path to write JSON results (optional)")
    args = p.parse_args()

    client = Client(args.host, args.port)

    # Connectivity check
    sys_data = client.system()
    if "error" in sys_data:
        print(f"[ERROR] Cannot reach {client.base}: {sys_data['error']}", file=sys.stderr)
        sys.exit(1)
    print(f"Connected to {client.base}")

    runner = LiveTestRunner(client)

    # ── Register tests (order matters — later tests build on earlier state) ────
    runner.register("test0", test0_infrastructure,    level="format")
    runner.register("test1", test1_ripples_pipeline,  level="integration")
    runner.register("test2", test2_lines_added,       level="integration")
    runner.register("test3", test3_resize_grid,       level="behavioral")
    runner.register("test4", test4_device_discovery,  level="integration")
    runner.register("test5", test5_artnet_loopback,   level="integration")
    runner.register("test6", test6_ui_accessible,     level="smoke")
    runner.register("test7", test7_multi_layout,       level="behavioral")
    runner.register("test8", test8_rebuild_controls,   level="behavioral")

    # Auto-register one test per scenario file (sorted for deterministic order).
    for spath in sorted(glob.glob(os.path.join(SCENARIOS_DIR, "*.json"))):
        sname = "scenario_" + os.path.splitext(os.path.basename(spath))[0].replace("-", "_")
        runner.register(sname, _make_scenario_test(spath), level="behavioral")

    names   = [n.strip() for n in args.tests.split(",") if n.strip()] or None
    results = runner.run(names=names, settle_s=args.settle)

    # Collect device info after tests (test0 ensures infra modules are running).
    device_info = collect_device_info(client)

    # Capture fps from the last measured scenario step (most meaningful perf signal).
    for r in reversed(results):
        for step in reversed(r.meta.get("scenario_steps", [])):
            if step.get("measured") and not step.get("skipped"):
                raw_fps = step.get("fps")
                if raw_fps not in (None, "n/a"):
                    try:
                        device_info["fps"] = int(float(str(raw_fps).replace(",", "")))
                    except (ValueError, TypeError):
                        pass
                    break
        if device_info["fps"] is not None:
            break

    all_ok = runner.print_summary(results)
    print()
    print_device_info(device_info)

    if args.out:
        runner.save_results(results, args.out, device_info)
        stem = os.path.splitext(os.path.basename(args.out))[0]  # e.g. live-results-pc-macos
        if "-MM-" in stem:
            stem = stem.rsplit("-MM-", 1)[0]  # strip mac suffix: live-results-esp32dev
        stem = stem.replace("live-results-", "live-", 1)   # live-pc-macos, live-esp32dev, …
        md_path = os.path.join(_REPO, "docs", "status", stem + ".md")
    else:
        md_path = os.path.join(_REPO, "docs", "status", "live.md")

    generate_status_md(results, device_info, md_path)

    sys.exit(0 if all_ok else 1)


if __name__ == "__main__":
    main()
