#!/usr/bin/env python3
"""deploy/run.py — verify devices are running via /api/system (HTTP) or serial.

Usage: python3 deploy/run.py [-<field> <value> ...] [--lines <n>] [--monitor <s>] [--reset] [--help]

Device selection (any field from devicelist.json):
  -type pc                 PC only
  -type esp32              all test:true ESP32 devices
  -mac <mac>               single ESP32 by MAC
  -ip  <ip>                single device by IP
  -port <path>             single device by serial port
  -env <env>               all test:true devices with this env
  -device_name <name>      single device by name
  (no args)                all test:true devices (PC + ESP32)

  --lines <n>       Serial lines to capture when no IP available (default: 50)
  --monitor <s>     Capture serial for N seconds instead of line-count mode.
                    Each line is timestamped. [MemBoot] and [MemLive] lines are
                    echoed to the console live.
  --reset           Toggle DTR before capturing to reboot the device so
                    [MemBoot] lines are captured from the start of boot.
                    Only effective with --monitor.

ESP32: prefers HTTP /api/system if ip present, else falls back to serial.
PC:    starts build/pc/projectMM, hits /api/system, stops server.

Log: deploy/run/run-<env>-MM-<last4>.log      (ESP32)
     deploy/run/run-pc-{platform}.log       (PC)
"""
import sys

sys.dont_write_bytecode = True

import argparse
import datetime
import json
import subprocess
import time
from pathlib import Path
from urllib.request import urlopen

sys.path.insert(0, ".")
from deploy._lib import parse_filters, pc_platform, select


def _write_run_md(md_path: Path, title: str, ok: bool,
                  sys_info: dict = None, log_path: str = "") -> None:
    now = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    status_icon = "✅" if ok else "❌"
    status = "PASS" if ok else "FAIL"
    lines = [
        f"# Run — {title}",
        "",
        f"{status_icon} **{status}** — {now}",
        "",
        "| Field | Value |",
        "|-------|-------|",
    ]
    if sys_info:
        fw   = sys_info.get("firmware_version", "")
        heap = sys_info.get("heap_free_kb")
        fps  = sys_info.get("system_fps")
        if fw:
            lines.append(f"| Firmware | {fw} |")
        if heap is not None:
            lines.append(f"| Heap free | {heap:.1f} KB |")
        if fps is not None:
            lines.append(f"| FPS | {fps:.0f} |")
    if log_path:
        lines.append(f"| Log | `{log_path}` |")
    lines.append("")
    md_path.parent.mkdir(parents=True, exist_ok=True)
    md_path.write_text("\n".join(lines), encoding="utf-8")


def main():
    p = argparse.ArgumentParser(description="Verify devices are running", add_help=False)
    p.add_argument("--help", "-h", action="store_true")
    p.add_argument("--lines", type=int, default=50)
    p.add_argument("--monitor", type=int, default=0, metavar="SECONDS")
    p.add_argument("--reset", action="store_true")
    p.add_argument("--connected", action="store_true",
                   help="Only check devices whose serial port exists on disk.")
    args, rest = p.parse_known_args()
    if args.help:
        print(__doc__)
        return 0

    filters = parse_filters(rest)
    devices = select(filters, default_test_true=not filters, connected_only=args.connected)

    if not devices:
        print("==> no matching devices in devicelist.json", file=sys.stderr)
        return 0

    print(f"==> run: {len(devices)} device(s) matched", file=sys.stderr)
    Path("deploy/run").mkdir(parents=True, exist_ok=True)

    pass_count = fail_count = 0

    for d in devices:
        dtype   = d.get("type", "esp32")
        env     = d.get("env", "pc")
        mac_raw = d.get("mac", "").replace(":", "")
        mac_id  = "MM-" + mac_raw[-4:].upper() if mac_raw else "unknown"
        name    = d.get("device_name", env)

        # ── PC ────────────────────────────────────────────────────────────────
        if dtype == "pc":
            plat = pc_platform()
            log_path = Path(f"deploy/run/run-pc-{plat}.log")
            print(f"  ==> run [PC / localhost] -> {log_path}", flush=True)
            exe = "projectMM.exe" if plat == "windows" else "projectMM"
            binary = Path(f"deploy/build/pc/{plat}/{exe}")
            if not binary.exists():
                print(f"  FAIL PC: {binary} not found", flush=True)
                fail_count += 1
                continue

            binary_abs = binary.resolve()
            cwd_pc = Path(f"deploy/build/pc/{plat}")
            cwd_pc.mkdir(parents=True, exist_ok=True)
            (cwd_pc / "state").mkdir(exist_ok=True)

            # Kill any leftover instance before starting a fresh one.
            if plat == "windows":
                subprocess.run(["taskkill", "/F", "/IM", "projectMM.exe"],
                               capture_output=True)
            else:
                subprocess.run(["pkill", "-f", "projectMM"], capture_output=True)
            time.sleep(0.5)

            with open(log_path, "w") as logf:
                srv = subprocess.Popen([str(binary_abs), "--count", "999999999"],
                                       stdout=logf, stderr=logf, cwd=str(cwd_pc))
            time.sleep(2)

            mem_path = log_path.with_name(log_path.stem + "-mem.log")
            try:
                resp = urlopen("http://localhost:80/api/system", timeout=5)
                body = resp.read().decode()
                with open(log_path, "a") as logf:
                    logf.write("\n--- /api/system ---\n")
                    logf.write(body + "\nPASS: run\n")

                # Build mem log: [MemBoot] from the flushed stdout file +
                # [MemLive] from the ring buffer (/api/log).
                # MemBoot uses plain printf (flushed at server.begin); MemLive
                # uses logPush so it only appears reliably via /api/log.
                mem_lines = []
                try:
                    pc_text = log_path.read_text(errors="replace")
                    mem_lines += [line for line in pc_text.splitlines() if "[MemBoot]" in line]
                except Exception:
                    pass
                try:
                    log_resp = urlopen("http://localhost:80/api/log", timeout=5)
                    log_data = json.loads(log_resp.read().decode())
                    entries = log_data.get("entries", [])
                    mem_lines += [e for e in entries if "[MemLive]" in e]
                except Exception:
                    pass
                if mem_lines:
                    mem_path.write_text("\n".join(mem_lines) + "\n")
                    print(f"    mem log -> {mem_path} ({len(mem_lines)} lines)", flush=True)
                else:
                    mem_path.write_text("# no [MemBoot] or [MemLive] lines captured\n")

                print("  PASS: run [PC]", flush=True)
                try:
                    sys_info = json.loads(body)
                except Exception:
                    sys_info = {}
                _write_run_md(Path(f"docs/status/run-pc-{plat}.md"),
                              f"PC ({plat})", True, sys_info, str(log_path))
                pass_count += 1
            except Exception as e:
                with open(log_path, "a") as logf:
                    logf.write(f"\nFAIL: run ({e})\n")
                print(f"  FAIL PC: /api/system error: {e}", flush=True)
                _write_run_md(Path(f"docs/status/run-pc-{plat}.md"),
                              f"PC ({plat})", False, log_path=str(log_path))
                fail_count += 1
            finally:
                srv.terminate()
                try:
                    srv.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    srv.kill()

        # ── ESP32 ─────────────────────────────────────────────────────────────
        else:
            port = d.get("port", "")
            ip   = d.get("ip", "")
            log_path = Path(f"deploy/run/run-{env}-{mac_id}.log")

            if ip and not (args.monitor and port):
                print(f"  ==> run [{name} / {ip}] -> {log_path}", flush=True)
                try:
                    resp = urlopen(f"http://{ip}:80/api/system", timeout=5)
                    body = resp.read().decode()
                    log_path.write_text(f"--- /api/system [{name}] ---\n{body}\nPASS: run\n")
                    print(f"  PASS: run [{name}]", flush=True)
                    try:
                        sys_info = json.loads(body)
                    except Exception:
                        sys_info = {}
                    _write_run_md(Path(f"docs/status/run-{env}-{mac_id}.md"),
                                  f"{name} ({env})", True, sys_info, str(log_path))
                    pass_count += 1
                except Exception as e:
                    log_path.write_text(f"FAIL: /api/system error: {e}\n")
                    print(f"  FAIL [{name}]: /api/system error: {e}", flush=True)
                    _write_run_md(Path(f"docs/status/run-{env}-{mac_id}.md"),
                                  f"{name} ({env})", False, log_path=str(log_path))
                    fail_count += 1

            elif port:
                if args.monitor:
                    print(f"  ==> monitor [{name} / {port}] {args.monitor}s -> {log_path}", flush=True)
                else:
                    print(f"  ==> run [{name} / {port}] {args.lines} lines -> {log_path}", flush=True)

                try:
                    import serial
                except ImportError:
                    print("  ERROR: pyserial not installed", flush=True)
                    fail_count += 1
                    continue

                collected = []
                mem_warn_count = 0
                try:
                    s = serial.Serial(port, 115200, timeout=1)

                    if args.monitor and args.reset:
                        # Toggle DTR low→high to trigger hardware reset so [MemBoot]
                        # lines are captured from the very start of boot.
                        s.setDTR(False)
                        time.sleep(0.1)
                        s.setDTR(True)
                        time.sleep(0.5)  # allow bootloader to start

                    if args.monitor:
                        deadline = time.time() + args.monitor
                        while time.time() < deadline:
                            line = s.readline().decode("utf-8", errors="replace").rstrip()
                            if not line:
                                continue
                            # USB CDC JTAG on ESP32-S3 can batch multiple printf
                            # calls into one USB packet; pyserial then returns a
                            # merged "line" hundreds of chars long.  Truncate so
                            # the log stays readable.
                            if len(line) > 250:
                                line = line[:250] + " ...[truncated]"
                            ts = datetime.datetime.now().strftime("%H:%M:%S.%f")[:-3]
                            collected.append(f"[{ts}] {line}")
                            if "[MemBoot]" in line or "[MemLive]" in line:
                                print(f"    {line}", flush=True)
                                if "[MemLive] WARNING" in line:
                                    mem_warn_count += 1
                    else:
                        s.timeout = 2
                        deadline = time.time() + args.lines * 0.5
                        while len(collected) < args.lines and time.time() < deadline:
                            line = s.readline().decode("utf-8", errors="replace").rstrip()
                            if line:
                                collected.append(line)

                    s.close()
                except Exception as e:
                    print(f"  ERROR reading {port}: {e}", flush=True)
                    _write_run_md(Path(f"docs/status/run-{env}-{mac_id}.md"),
                                  f"{name} ({env})", False)
                    fail_count += 1
                    continue

                # If the device has an IP, append /api/system so the log still
                # contains the structured JSON response it had before --monitor.
                if args.monitor and ip:
                    try:
                        resp = urlopen(f"http://{ip}:80/api/system", timeout=5)
                        collected.append("\n--- /api/system ---")
                        collected.append(resp.read().decode())
                    except Exception:
                        pass

                log_path.write_text("\n".join(collected) + "\nPASS: run\n")

                if args.monitor:
                    # Match only lines where the tag is the first token after the
                    # timestamp ("] [MemBoot]"), not embedded mid-line from a long
                    # printf that runs into the next serial output without a newline.
                    mem_lines = [line for line in collected
                                 if "] [MemBoot]" in line or "] [MemLive]" in line]

                    # USB CDC JTAG (ESP32-S3) batches rapid printf calls into one
                    # USB packet; pyserial sees it as one long line and truncates at
                    # 250 chars.  LOG_HEALTH lines emitted during runSetup() are lost
                    # this way.  Supplement from the ring buffer via /api/log.
                    if ip:
                        try:
                            log_resp = urlopen(f"http://{ip}:80/api/log", timeout=5)
                            ring = json.loads(log_resp.read().decode()).get("entries", [])
                            seen = set(line.split("] ", 1)[-1] for line in mem_lines)
                            for entry in ring:
                                if "[MemLive]" in entry and entry not in seen:
                                    mem_lines.append(entry)
                                    seen.add(entry)
                        except Exception:
                            pass

                    mem_path = log_path.with_name(log_path.stem + "-mem.log")
                    if mem_lines:
                        mem_path.write_text("\n".join(mem_lines) + "\n")
                        print(f"    mem log -> {mem_path} ({len(mem_lines)} lines)", flush=True)

                warn_note = f", {mem_warn_count} [MemLive] warning(s)" if mem_warn_count else ""
                print(f"  PASS: run [{name}] ({len(collected)} lines{warn_note})", flush=True)
                _write_run_md(Path(f"docs/status/run-{env}-{mac_id}.md"),
                              f"{name} ({env})", True, log_path=str(log_path))
                pass_count += 1
            else:
                print(f"  SKIP {name}: no ip or port in devicelist.json", flush=True)

    print(f"\n=== run.py: {pass_count} passed, {fail_count} failed ===", flush=True)
    return 1 if fail_count > 0 else 0


if __name__ == "__main__":
    sys.exit(main())
