#!/usr/bin/env python3
"""deploy/ui.py — browser-based deploy UI.

Usage: uv run deploy/ui.py [--port N] [--no-open]

Starts a local HTTP server and opens a page where all deploy scripts can be
triggered with configurable arguments. Output streams live via SSE.
Stdlib only: no extra dependencies beyond uv itself.
"""
import sys

sys.dont_write_bytecode = True

import argparse
import base64
import json
import os
import subprocess
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse

PROJECT_ROOT = Path(__file__).parent.parent
DEVICELIST = PROJECT_ROOT / "deploy" / "devicelist.json"

_logo_path = PROJECT_ROOT / "docs" / "assets" / "moonlight-logo.png"
_LOGO_DATA_URL = (
    "data:image/png;base64," + base64.b64encode(_logo_path.read_bytes()).decode()
    if _logo_path.exists()
    else ""
)

# Script catalogue: drives both the UI cards and the /run endpoint.
# arg types: bool=checkbox, int/float=number input, str=text input,
#   select=fixed dropdown, env_select/group_select/device_ip=dynamic from devicelist
SCRIPTS = [
    {
        "id": "devicelist",
        "group": "Utilities",
        "label": "Update Device List",
        "script": "deploy/devicelist.py",
        "args": [
            {"flag": "--reset", "label": "DTR reset", "type": "bool"},
            {"flag": "--timeout", "label": "Timeout (s)", "type": "int", "default": 5},
        ],
    },
    {
        "id": "summarise",
        "group": "Utilities",
        "label": "Summarise Status",
        "script": "deploy/summarise.py",
        "args": [],
    },
    {
        "id": "live_single",
        "group": "Utilities",
        "label": "Live Tests (single host)",
        "script": "deploy/live.py",
        "args": [
            {"flag": "--host", "label": "Host IP", "type": "device_ip"},
            {"flag": "--port", "label": "Port", "type": "int", "default": 80},
            {"flag": "--tests", "label": "Tests (comma-sep)", "type": "str", "default": ""},
            {"flag": "--settle", "label": "Settle (s)", "type": "float", "default": 0.5},
        ],
    },
    {
        "id": "wifi",
        "group": "Utilities",
        "label": "WiFi Credentials",
        "script": "deploy/wifi.py",
        "args": [
            {"flag": "--ssid", "label": "SSID", "type": "str", "default": ""},
            {"flag": "--password", "label": "Password", "type": "str", "default": ""},
            {"flag": "--show", "label": "Show current", "type": "bool"},
        ],
    },
    {
        "id": "scenario",
        "group": "Utilities",
        "label": "Scenarios",
        "script": "deploy/scenario.py",
        "args": [
            {"flag": "--host", "label": "Host IP", "type": "device_ip"},
            {"flag": "--port", "label": "Port", "type": "int", "default": 80},
            {"flag": "--scenario", "label": "Scenario name", "type": "str", "default": ""},
            {"flag": "--settle", "label": "Settle (s)", "type": "float", "default": 1.5},
            {"flag": "--compare-baseline", "label": "Compare baseline", "type": "bool"},
            {"flag": "--update-baseline", "label": "Update baseline", "type": "bool"},
            {"flag": "--no-cleanup", "label": "No cleanup", "type": "bool"},
            {"flag": "--list", "label": "List scenarios", "type": "bool"},
        ],
    },
    {
        "id": "codeanalysis",
        "group": "Utilities",
        "label": "Code Analysis",
        "script": "deploy/codeanalysis.py",
        "args": [],
    },
    {
        "id": "mkdocs",
        "group": "Utilities",
        "label": "MkDocs Serve",
        "script": "deploy/start_mkdocs.py",
        "args": [
            {"flag": "--dev-addr", "label": "Address", "type": "str", "default": "127.0.0.1:8000"},
        ],
    },
    {
        "id": "build_pc",
        "group": "PC",
        "label": "Build",
        "script": "deploy/build.py",
        "fixed_args": ["-target", "pc"],
        "args": [],
    },
    {
        "id": "start_pc_server",
        "group": "PC",
        "label": "Start Server",
        "script": "deploy/start_pc.py",
        "args": [],
    },
    {
        "id": "unittest",
        "group": "PC",
        "label": "Unit Tests",
        "script": "deploy/unittest.py",
        "args": [],
    },
    {
        "id": "run_pc",
        "group": "PC",
        "label": "Run / Verify",
        "script": "deploy/run.py",
        "fixed_args": ["-type", "pc"],
        "args": [],
    },
    {
        "id": "buildToRun_pc",
        "group": "PC",
        "label": "Build + Run (full PC)",
        "script": "deploy/buildToRun_pc.py",
        "args": [],
    },
    {
        "id": "live_pc",
        "group": "PC",
        "label": "Live Tests",
        "script": "deploy/live_pc.py",
        "args": [],
    },
    {
        "id": "build_esp32",
        "group": "ESP32",
        "label": "Build",
        "script": "deploy/build.py",
        "args": [
            {"flag": "-target", "label": "Target env", "type": "env_select"},
        ],
    },
    {
        "id": "flash",
        "group": "ESP32",
        "label": "Flash",
        "script": "deploy/flash.py",
        "args": [
            {"flag": "--workers", "label": "Workers", "type": "int", "default": 4},
            {"flag": "--connected", "label": "Connected only", "type": "bool"},
            {"flag": "-env", "label": "Env", "type": "env_select"},
            {"flag": "-group", "label": "Group", "type": "group_select"},
            {"flag": "-ip", "label": "Single IP", "type": "device_ip"},
            {"flag": "-port", "label": "Port", "type": "port_select"},
        ],
    },
    {
        "id": "flashfs",
        "group": "ESP32",
        "label": "Flash LittleFS",
        "script": "deploy/flashfs.py",
        "args": [
            {"flag": "--wifi", "label": "Include WiFi creds", "type": "bool"},
            {"flag": "-env", "label": "Env", "type": "env_select"},
            {"flag": "-group", "label": "Group", "type": "group_select"},
            {"flag": "-ip", "label": "Single IP", "type": "device_ip"},
        ],
    },
    {
        "id": "run_esp32",
        "group": "ESP32",
        "label": "Run / Verify",
        "script": "deploy/run.py",
        "args": [
            {"flag": "-env", "label": "Env", "type": "env_select"},
            {"flag": "-group", "label": "Group", "type": "group_select"},
            {"flag": "-ip", "label": "Single IP", "type": "device_ip"},
            {"flag": "--lines", "label": "Log lines", "type": "int", "default": 50},
            {"flag": "--monitor", "label": "Monitor (s)", "type": "int", "default": 0},
            {"flag": "--reset", "label": "DTR reset", "type": "bool"},
            {"flag": "--connected", "label": "Connected only", "type": "bool"},
        ],
    },
    {
        "id": "erase_flash",
        "group": "ESP32",
        "label": "Erase Flash",
        "script": "deploy/erase_flash.py",
        "args": [
            {"flag": "-env", "label": "Env", "type": "env_select"},
            {"flag": "-group", "label": "Group", "type": "group_select"},
            {"flag": "-ip", "label": "Single IP", "type": "device_ip"},
        ],
    },
    {
        "id": "buildToRun_esp32",
        "group": "ESP32",
        "label": "Build + Flash (full ESP32)",
        "script": "deploy/buildToRun_esp32.py",
        "args": [
            {"flag": "--flashfs", "label": "Also flash LittleFS", "type": "bool"},
            {"flag": "--group", "label": "Group", "type": "group_select"},
            {"flag": "--workers", "label": "Workers", "type": "int", "default": 4},
        ],
    },
    {
        "id": "live_esp32",
        "group": "ESP32",
        "label": "Live Tests",
        "script": "deploy/live_esp32.py",
        "args": [
            {"flag": "--group", "label": "Group", "type": "group_select"},
            {"flag": "--workers", "label": "Workers", "type": "int", "default": 4},
        ],
    },
    {
        "id": "all",
        "group": "Pipeline",
        "label": "Full Pipeline",
        "script": "deploy/all.py",
        "args": [
            {"flag": "--flashfs", "label": "Also flash LittleFS", "type": "bool"},
        ],
    },
    {
        "id": "precommit",
        "group": "CI",
        "label": "Pre-commit (clang-format + ruff)",
        "script": "pre-commit",
        "fixed_args": ["run", "--all-files"],
        "args": [],
    },
    {
        "id": "footprint_esp32dev",
        "group": "CI",
        "label": "Footprint (esp32dev)",
        "script": "scripts/esp32_footprint.py",
        "fixed_args": ["--log", "deploy/build/esp32/esp32dev/build.log"],
        "args": [],
    },
    {
        "id": "footprint_esp32s3",
        "group": "CI",
        "label": "Footprint (esp32s3)",
        "script": "scripts/esp32_footprint.py",
        "fixed_args": ["--log", "deploy/build/esp32/esp32s3_n16r8/build.log"],
        "args": [],
    },
]

GROUP_ORDER = ["Utilities", "PC", "ESP32", "Pipeline", "CI"]

# Run state: run_id -> {lines, done, exit, proc}
_runs: dict = {}
_lock = threading.Lock()
_counter = [0]


def _next_id() -> str:
    with _lock:
        _counter[0] += 1
        return str(_counter[0])


def _load_devices() -> list:
    if not DEVICELIST.exists():
        return []
    try:
        return json.loads(DEVICELIST.read_text())
    except Exception:
        return []


def _start_run(script: str, extra_args: list) -> str:
    run_id = _next_id()
    cmd = ["uv", "run", script] + extra_args
    env = {**os.environ, "PYTHONUTF8": "1", "NO_COLOR": "1"}
    proc = subprocess.Popen(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        cwd=str(PROJECT_ROOT),
        env=env,
    )
    with _lock:
        _runs[run_id] = {"lines": [], "done": False, "exit": None, "proc": proc}

    def _reader():
        for line in proc.stdout:
            with _lock:
                _runs[run_id]["lines"].append(line.rstrip())
        proc.wait()
        with _lock:
            _runs[run_id]["done"] = True
            _runs[run_id]["exit"] = proc.returncode

    threading.Thread(target=_reader, daemon=True).start()
    return run_id


# HTML template: __SCRIPTS__ is replaced at serve time with JSON
HTML_TEMPLATE = r"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>projectMM Deploy</title>
<link rel="icon" type="image/png" href="__LOGO__">
<style>
:root{--bg:#1e1e1e;--bg2:#252526;--bg3:#2d2d30;--fg:#d4d4d4;--fg2:#858585;--accent:#0e639c;--accent-h:#1177bb;--border:#3c3c3c;--ok:#4ec9b0;--err:#f44747;--run:#dcdcaa}
*{box-sizing:border-box;margin:0;padding:0}
body{background:var(--bg);color:var(--fg);font-family:'Segoe UI',system-ui,sans-serif;font-size:13px;display:flex;flex-direction:column;height:100vh;overflow:hidden}
#header{background:var(--bg2);padding:6px 10px;display:flex;align-items:center;gap:10px;border-bottom:1px solid var(--border);flex-shrink:0}
#header h1{font-size:13px;font-weight:600;white-space:nowrap}
#header label{color:var(--fg2);font-size:12px;white-space:nowrap}
#logo{height:22px;width:22px;object-fit:contain;flex-shrink:0}
#help-btn{background:var(--bg3);color:var(--fg2);border:1px solid var(--border);border-radius:50%;width:20px;height:20px;display:flex;align-items:center;justify-content:center;font-size:11px;font-weight:700;text-decoration:none;flex-shrink:0;line-height:1}
#help-btn:hover{background:var(--accent);color:#fff;border-color:var(--accent)}
select,input[type=text],input[type=number]{background:var(--bg3);color:var(--fg);border:1px solid var(--border);border-radius:2px;padding:3px 6px;font-size:12px}
select:focus,input:focus{outline:1px solid var(--accent)}
#dev-info{color:var(--fg2);font-size:11px;font-family:monospace}
#scripts{flex:1;overflow-y:auto;padding:8px;display:flex;flex-direction:column;gap:6px}
.group{border:1px solid var(--border);border-radius:3px}
.group-title{background:var(--bg3);padding:4px 8px;font-size:11px;font-weight:600;text-transform:uppercase;letter-spacing:.5px;color:var(--fg2)}
.group-cards{display:flex;flex-wrap:wrap;gap:6px;padding:6px}
.card{background:var(--bg2);border:1px solid var(--border);border-radius:3px;padding:6px 8px;min-width:190px;max-width:310px;display:flex;flex-direction:column;gap:4px}
.card-label{font-weight:600;font-size:12px}
.card-script{color:var(--fg2);font-size:10px;font-family:monospace}
.args{display:flex;flex-direction:column;gap:3px}
.arg-row{display:flex;align-items:center;gap:4px}
.arg-row label{color:var(--fg2);font-size:11px;min-width:90px;flex-shrink:0}
.arg-row input[type=number]{width:60px}
.arg-row input[type=text]{width:110px}
.arg-row select{flex:1;min-width:0}
.card-footer{display:flex;align-items:center;gap:6px;margin-top:2px}
button{background:var(--accent);color:#fff;border:none;border-radius:2px;padding:3px 10px;font-size:12px;cursor:pointer}
button:hover{background:var(--accent-h)}
button.stop-btn{background:#6b2020}
button.stop-btn:hover{background:#8b2020}
button.clear-btn{background:transparent;color:var(--fg2);font-size:11px;padding:2px 6px;border:1px solid var(--border)}
button.clear-btn:hover{background:var(--bg3);color:var(--fg)}
.dot{width:8px;height:8px;border-radius:50%;background:var(--border);flex-shrink:0}
.dot.running{background:var(--run);animation:pulse 1s infinite}
.dot.pass{background:var(--ok)}
.dot.fail{background:var(--err)}
@keyframes pulse{0%,100%{opacity:1}50%{opacity:.4}}
#out-panel{height:200px;background:var(--bg);border-top:1px solid var(--border);display:flex;flex-direction:column;flex-shrink:0}
#out-drag{height:5px;background:var(--border);cursor:ns-resize;flex-shrink:0;transition:background .15s}
#out-drag:hover,#out-drag.active{background:var(--accent)}
#out-header{background:var(--bg2);padding:3px 8px;font-size:11px;color:var(--fg2);display:flex;align-items:center;gap:8px;border-bottom:1px solid var(--border)}
#out-label{font-weight:600;color:var(--fg);font-size:12px}
#out-log{flex:1;overflow-y:auto;padding:4px 8px;font-family:monospace;font-size:12px;white-space:pre-wrap;word-break:break-all;line-height:1.4}
</style>
</head>
<body>
<div id="header">
  <img id="logo" src="__LOGO__" alt="">
  <h1>projectMM Deploy</h1>
  <label for="dev-sel">Device:</label>
  <select id="dev-sel"><option value="">-- all / default --</option></select>
  <span id="dev-info" style="flex:1"></span>
  <a id="help-btn" href="https://ewowi.github.io/projectMM/developer-guide/deploy/" target="_blank" title="Deploy docs">?</a>
</div>
<div id="scripts"></div>
<div id="out-panel">
  <div id="out-drag"></div>
  <div id="out-header">
    <span>Output:</span>
    <span id="out-label"></span>
    <span style="flex:1"></span>
    <button class="clear-btn" onclick="clearLog()">Clear</button>
  </div>
  <div id="out-log"></div>
</div>
<script>
const SCRIPTS = __SCRIPTS__;
const GROUP_ORDER = ["Utilities","PC","ESP32","Pipeline","CI"];
let devices = [];

async function loadDevices() {
  try { devices = await (await fetch('/devices')).json(); } catch(e) { devices = []; }
  renderDevDrop();
  updateDynSelects(getSelDev());
}

function renderDevDrop() {
  const sel = document.getElementById('dev-sel');
  const prev = sel.value;
  while (sel.options.length > 1) sel.remove(1);
  for (const d of devices) {
    if (!d.ip) continue;
    const o = new Option(
      (d.device_name || d.mac || d.ip) + (d.env ? ' ['+d.env+']' : ''),
      JSON.stringify(d)
    );
    sel.appendChild(o);
  }
  for (let i = 0; i < sel.options.length; i++) {
    if (sel.options[i].value === prev) { sel.value = prev; break; }
  }
}

function getSelDev() {
  const v = document.getElementById('dev-sel').value;
  if (!v) return null;
  try { return JSON.parse(v); } catch { return null; }
}

function argId(sid, flag) {
  return 'a-'+sid+'-'+flag.replace(/^-+/,'').replace(/-/g,'_');
}

function getEnvOpts()   { return [...new Set(devices.filter(d=>d.env).map(d=>d.env))].map(e=>[e,e]); }
function getGroupOpts() { return [...new Set(devices.filter(d=>d.group).map(d=>d.group))].map(g=>[g,g]); }
function getIpOpts()    { return devices.filter(d=>d.ip).map(d=>[d.ip, (d.device_name||d.ip)]); }
function getPortOpts()  { return devices.filter(d=>d.port).map(d=>[d.port, d.device_name ? d.device_name+' ('+d.port+')' : d.port]); }

function repopulate(sel, pairs, val) {
  const keep = val || sel.value;
  while (sel.options.length > 1) sel.remove(1);
  for (const [v,t] of pairs) sel.appendChild(new Option(t, v));
  if (keep) sel.value = keep;
}

function updateDynSelects(dev) {
  for (const s of SCRIPTS) {
    for (const a of (s.args||[])) {
      const el = document.getElementById(argId(s.id, a.flag));
      if (!el) continue;
      if (a.type==='env_select')   repopulate(el, getEnvOpts(),   dev&&dev.env);
      else if (a.type==='group_select') repopulate(el, getGroupOpts(), dev&&dev.group);
      else if (a.type==='device_ip')    repopulate(el, getIpOpts(),    dev&&dev.ip);
      else if (a.type==='port_select')  repopulate(el, getPortOpts(),  dev&&dev.port);
    }
  }
}

function renderAll() {
  const cont = document.getElementById('scripts');
  cont.innerHTML = '';
  const gs = {};
  for (const s of SCRIPTS) (gs[s.group]=gs[s.group]||[]).push(s);
  for (const g of GROUP_ORDER) {
    if (!gs[g]) continue;
    const wrap = document.createElement('div'); wrap.className='group';
    const hdr = document.createElement('div'); hdr.className='group-title'; hdr.textContent=g;
    const cards = document.createElement('div'); cards.className='group-cards';
    for (const s of gs[g]) cards.appendChild(makeCard(s));
    wrap.append(hdr, cards);
    cont.appendChild(wrap);
  }
}

function makeCard(s) {
  const card = document.createElement('div');
  card.className='card'; card.id='card-'+s.id;

  const lbl = document.createElement('div'); lbl.className='card-label'; lbl.textContent=s.label;
  const scr = document.createElement('div'); scr.className='card-script';
  scr.textContent = s.script + (s.fixed_args ? ' '+s.fixed_args.join(' ') : '');
  card.append(lbl, scr);

  if (s.args && s.args.length) {
    const ad = document.createElement('div'); ad.className='args';
    for (const a of s.args) ad.appendChild(makeArgRow(s.id, a));
    card.appendChild(ad);
  }

  const foot = document.createElement('div'); foot.className='card-footer';
  const btn = document.createElement('button');
  btn.id='btn-'+s.id; btn.textContent='Run';
  btn.onclick = () => toggleScript(s.id);
  const dot = document.createElement('div');
  dot.className='dot'; dot.id='dot-'+s.id;
  foot.append(btn, dot);
  card.appendChild(foot);
  return card;
}

function makeArgRow(sid, a) {
  const row = document.createElement('div'); row.className='arg-row';
  const id = argId(sid, a.flag);
  const lbl = document.createElement('label'); lbl.htmlFor=id; lbl.textContent=a.label;
  row.appendChild(lbl);

  let el;
  if (a.type==='bool') {
    el = document.createElement('input'); el.type='checkbox';
    if (a.default) el.checked=true;
  } else if (a.type==='int' || a.type==='float') {
    el = document.createElement('input'); el.type='number';
    if (a.type==='float') el.step='0.1';
    if (a.default!=null) el.value=a.default;
  } else if (a.type==='str') {
    el = document.createElement('input'); el.type='text';
    el.placeholder=a.flag;
    if (a.default!=null && a.default!='') el.value=a.default;
  } else if (a.type==='select') {
    el = document.createElement('select');
    for (const opt of a.options) {
      const o = new Option(opt,opt); if (opt===a.default) o.selected=true;
      el.appendChild(o);
    }
  } else if (a.type==='env_select') {
    el = document.createElement('select');
    el.innerHTML='<option value="">-- env --</option>';
  } else if (a.type==='group_select') {
    el = document.createElement('select');
    el.innerHTML='<option value="">-- group --</option>';
  } else if (a.type==='device_ip') {
    el = document.createElement('select');
    el.innerHTML='<option value="">-- ip --</option>';
  } else if (a.type==='port_select') {
    el = document.createElement('select');
    el.innerHTML='<option value="">-- port --</option>';
  } else {
    el = document.createElement('input'); el.type='text';
  }
  el.id = id;
  row.appendChild(el);
  return row;
}

function buildArgs(s) {
  const args = [...(s.fixed_args||[])];
  for (const a of (s.args||[])) {
    const el = document.getElementById(argId(s.id, a.flag));
    if (!el) continue;
    if (a.type==='bool') { if (el.checked) args.push(a.flag); }
    else { if (el.value) args.push(a.flag, el.value); }
  }
  return args;
}

const _active = {};  // scriptId -> run_id

async function toggleScript(sid) {
  const s = SCRIPTS.find(x=>x.id===sid);
  if (!s) return;
  const btn = document.getElementById('btn-'+s.id);
  const dot = document.getElementById('dot-'+s.id);

  if (_active[s.id]) {
    await fetch('/stop/'+_active[s.id], {method:'POST'});
    delete _active[s.id];
    btn.textContent='Run'; btn.className='';
    dot.className='dot';
    return;
  }

  const argList = buildArgs(s);
  dot.className='dot running';
  btn.textContent='Stop'; btn.className='stop-btn';

  const log = document.getElementById('out-log');
  document.getElementById('out-label').textContent = s.label;
  log.textContent = '> uv run '+s.script+(argList.length?' '+argList.join(' '):'')+'\n';

  const {run_id} = await (await fetch('/run', {
    method:'POST',
    headers:{'Content-Type':'application/json'},
    body: JSON.stringify({script:s.script, args:argList})
  })).json();
  _active[s.id] = run_id;

  const src = new EventSource('/stream/'+run_id);
  src.onmessage = e => {
    log.textContent += JSON.parse(e.data)+'\n';
    log.scrollTop = log.scrollHeight;
  };
  src.addEventListener('done', e => {
    src.close();
    delete _active[s.id];
    const exit = JSON.parse(e.data).exit;
    btn.textContent='Run'; btn.className='';
    dot.className = 'dot '+(exit===0?'pass':'fail');
    log.textContent += '\n[exit '+exit+']\n';
    log.scrollTop = log.scrollHeight;
    if (s.id==='devicelist') loadDevices();
  });
  src.onerror = () => {
    src.close();
    delete _active[s.id];
    btn.textContent='Run'; btn.className='';
  };
}

function clearLog() {
  document.getElementById('out-log').textContent='';
  document.getElementById('out-label').textContent='';
}

document.getElementById('dev-sel').addEventListener('change', () => {
  const dev = getSelDev();
  const info = document.getElementById('dev-info');
  info.textContent = dev
    ? [dev.ip, dev.env, dev.group].filter(Boolean).join(' / ')
    : '';
  updateDynSelects(dev);
});

(function(){
  const panel=document.getElementById('out-panel');
  const drag=document.getElementById('out-drag');
  let on=false,sy=0,sh=0;
  drag.addEventListener('mousedown',e=>{
    on=true; sy=e.clientY; sh=panel.offsetHeight;
    drag.classList.add('active'); e.preventDefault();
  });
  document.addEventListener('mousemove',e=>{
    if(!on) return;
    const h=Math.max(60,Math.min(window.innerHeight-80,sh+(sy-e.clientY)));
    panel.style.height=h+'px';
  });
  document.addEventListener('mouseup',()=>{on=false;drag.classList.remove('active');});
})();

renderAll();
loadDevices();
</script>
</body>
</html>
"""


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def _json(self, data, status=200):
        body = json.dumps(data).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        path = urlparse(self.path).path
        if path == "/":
            self._html()
        elif path == "/devices":
            self._json(_load_devices())
        elif path.startswith("/stream/"):
            self._stream(path[len("/stream/"):])
        elif path in ("/favicon.ico", "/favicon.png") and _logo_path.exists():
            body = _logo_path.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "image/png")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "max-age=86400")
            self.end_headers()
            self.wfile.write(body)
        else:
            self.send_error(404)

    def do_POST(self):
        path = urlparse(self.path).path
        if path == "/run":
            n = int(self.headers.get("Content-Length", 0))
            body = json.loads(self.rfile.read(n))
            run_id = _start_run(body["script"], body.get("args", []))
            self._json({"run_id": run_id})
        elif path.startswith("/stop/"):
            run_id = path[len("/stop/"):]
            with _lock:
                run = _runs.get(run_id)
            if run:
                try:
                    run["proc"].terminate()
                except Exception:
                    pass
            self._json({"ok": True})
        else:
            self.send_error(404)

    def _stream(self, run_id: str):
        with _lock:
            exists = run_id in _runs
        if not exists:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Cache-Control", "no-cache")
        self.send_header("X-Accel-Buffering", "no")
        self.end_headers()
        pos = 0
        try:
            while True:
                with _lock:
                    run = _runs[run_id]
                    new_lines = list(run["lines"][pos:])
                    done = run["done"]
                    exit_code = run["exit"]
                    total = len(run["lines"])
                for line in new_lines:
                    self.wfile.write(("data: " + json.dumps(line) + "\n\n").encode())
                    pos += 1
                if done and pos >= total:
                    self.wfile.write(
                        ("event: done\ndata: " + json.dumps({"exit": exit_code}) + "\n\n").encode()
                    )
                    self.wfile.flush()
                    break
                if new_lines:
                    self.wfile.flush()
                time.sleep(0.1)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def _html(self):
        body = (
            HTML_TEMPLATE
            .replace("__SCRIPTS__", json.dumps(SCRIPTS))
            .replace("__LOGO__", _LOGO_DATA_URL)
            .encode()
        )
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def main():
    p = argparse.ArgumentParser(description="projectMM deploy UI")
    p.add_argument("--port", type=int, default=7890)
    args = p.parse_args()

    server = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    url = f"http://127.0.0.1:{args.port}/"
    print(f"Deploy UI: {url}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopped.", flush=True)


if __name__ == "__main__":
    main()
