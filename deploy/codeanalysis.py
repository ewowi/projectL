#!/usr/bin/env python3
"""
Code analysis tool for projectMM.

Collects per-module and per-core-file static metrics and writes
docs/status/codeanalysis.md, grouped by category with a Core Infrastructure
section at the top. RAG indicators flag values above the aspirational
(amber) or CI (red) thresholds.
Exits 1 if any CI threshold is exceeded.

Usage:
    uv run deploy/codeanalysis.py

Requires:
    - lizard installed (uv sync --extra dev)
    - PC test binary built (uv run deploy/build.py -target pc)
    - ESP32 firmware.map present for static RAM (uv run deploy/build.py -target esp32dev)
"""

import functools
import re
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

sys.dont_write_bytecode = True

# ---------------------------------------------------------------------------
# Thresholds
# ---------------------------------------------------------------------------
# CI thresholds: script exits 1 if exceeded (blocks merge).
# Module thresholds apply to registered module types (src/modules/).
CI_MAX_LOC = 400
CI_MAX_CC = 25    # aspirational is 10; existing renderers reach 22
CI_MAX_STATIC_RAM = 512

# Core thresholds are higher: infrastructure files (Scheduler, ModuleManager)
# are legitimately larger and more complex than individual modules.
CI_MAX_LOC_CORE = 800    # above current max: ModuleManager 732 LOC
CI_MAX_CC_CORE = 60      # above current max: Scheduler CC 53
CI_MAX_STATIC_RAM_CORE = 4096  # Logger ring buffer + Runtime statics = ~2 KB; 4 KB flags new surprises

# Aspirational targets: shown as amber in the report but do not fail CI.
AMBER_LOC = 150
AMBER_CC = 10
AMBER_STATIC_RAM = 1   # any static RAM in a module is worth noting
AMBER_CLASS_SIZE = 300
RED_CLASS_SIZE = 800
AMBER_RUNTIME = 1024   # classSize + controls[] + pendingProps_
RED_RUNTIME = 4096

ROOT = Path(__file__).parent.parent
SRC_ROOTS = [ROOT / "src" / "modules", ROOT / "src" / "core"]
CORE_DIR = ROOT / "src" / "core"
MAP_FILE = ROOT / ".pio" / "build" / "esp32dev" / "firmware.map"
OUT_FILE = ROOT / "docs" / "status" / "codeanalysis.md"

_TESTS_BINS = [
    ROOT / "deploy" / "build" / "pc" / "macos" / "tests" / "tests",
    ROOT / "deploy" / "build" / "pc" / "linux" / "tests" / "tests",
    ROOT / "deploy" / "build" / "pc" / "windows" / "tests" / "tests.exe",
]

# Maps core file stem -> C++ class name used in the CORESIZE output.
# Stems without a class (free-function files) are absent from this dict.
_CORE_CLASS_NAME: dict[str, str] = {
    "Module":          "Module",
    "StatefulModule":  "StatefulModuleBase",
    "ProducerModule":  "ProducerModule",
    "ConsumerModule":  "ConsumerModule",
    "Scheduler":       "Scheduler",
    "ModuleManager":   "ModuleManager",
    "KvStore":         "KvStore",
    "TypeRegistry":    "TypeRegistry",
    "HttpServer":      "HttpServer",
    "WsServer":        "WsServer",
    "PhysMap":         "PhysMap",
    "Timing":          "ModuleTiming",
}

_CATEGORY_ORDER = ["effect", "layer", "layout", "modifier", "driver", "system", "network", ""]
_CATEGORY_TITLES = {
    "effect":   "Effects",
    "layer":    "Layers",
    "layout":   "Layouts",
    "modifier": "Modifiers",
    "driver":   "Drivers",
    "system":   "System",
    "network":  "Network",
    "":         "Other",
}

# Unified table header used by every section (11 columns).
_TABLE_HDR = (
    "| Name | LOC | Fns | Max CC | Static RAM (B) | classSize (B) | Runtime (B) | Heap setup | Heap loop | Blocking | Leak? |"
)
_TABLE_SEP = (
    "|------|----:|----:|-------:|---------------:|--------------:|------------:|:-----------|:----------|:---------|:------|"
)


# ---------------------------------------------------------------------------
# RAG cell formatters
# ---------------------------------------------------------------------------

def _rag(value: int, amber: int, red: int) -> str:
    """Format value with a 🔴/🟡/🟢 prefix based on thresholds."""
    if value > red:
        return f"🔴 {value}"
    if value > amber:
        return f"🟡 {value}"
    return f"🟢 {value}"


def _cell_loc(v: int, *, core: bool = False) -> str:
    return _rag(v, AMBER_LOC, CI_MAX_LOC_CORE if core else CI_MAX_LOC)


def _cell_cc(v: int, *, core: bool = False) -> str:
    return _rag(v, AMBER_CC, CI_MAX_CC_CORE if core else CI_MAX_CC)


def _cell_ram(v: int, *, core: bool = False) -> str:
    if v == 0:
        return "0"
    red = CI_MAX_STATIC_RAM_CORE if core else CI_MAX_STATIC_RAM
    return _rag(v, 0, red - 1)


def _cell_size(v: int | None) -> str:
    if v is None:
        return "-"
    if v == 0:
        return ""
    return _rag(v, AMBER_CLASS_SIZE, RED_CLASS_SIZE)


def _cell_runtime(v: int | None) -> str:
    if v is None:
        return "-"
    if v == 0:
        return ""
    return _rag(v, AMBER_RUNTIME, RED_RUNTIME)


def _cell_violation(text: str) -> str:
    if not text:
        return ""
    return f"🔴 `{text}`"


# ---------------------------------------------------------------------------
# Source file lookup
# ---------------------------------------------------------------------------

def find_source_file(type_name: str) -> Path | None:
    """Find the header file that defines `class TypeName`."""
    pattern = re.compile(rf"\bclass\s+{re.escape(type_name)}\b")
    for src_root in SRC_ROOTS:
        for path in sorted(src_root.rglob("*.h")):
            try:
                if pattern.search(path.read_text(errors="replace")):
                    return path
            except OSError:
                pass
    return None


# ---------------------------------------------------------------------------
# Lizard: LOC, function count, max cyclomatic complexity
# ---------------------------------------------------------------------------

def run_lizard(path: Path) -> dict:
    """Return {loc, functions, max_cc} via lizard Python API."""
    try:
        import lizard  # type: ignore[import]

        result = lizard.analyze_file(str(path))
        fns = result.function_list or []
        max_cc = max((f.cyclomatic_complexity for f in fns), default=0)
        return {"loc": result.nloc, "functions": len(fns), "max_cc": max_cc}
    except ImportError:
        print("WARNING: lizard not found — install with: uv sync --extra dev", file=sys.stderr)
        return {"loc": 0, "functions": 0, "max_cc": 0}
    except Exception:
        return {"loc": 0, "functions": 0, "max_cc": 0}


# ---------------------------------------------------------------------------
# Static RAM: firmware.map BSS + data per .cpp.o
# ---------------------------------------------------------------------------

@functools.lru_cache(maxsize=1)
def _load_dram_map() -> dict[str, int]:
    """
    Parse .dram0.data and .dram0.bss sections from firmware.map once.
    Returns {obj_path -> bytes} keyed by the path as it appears in the map
    (forward-slash normalised), e.g.
      '.pio/build/esp32dev/src/core/Logger.cpp.o'
      'lib/libbt.a(bt.c.o)'
    Only lines that carry a non-zero size and look like a file reference
    (contain '/' or '.o' or '.a(') are included.
    """
    if not MAP_FILE.exists():
        return {}
    lines = MAP_FILE.read_text(errors="replace").splitlines()
    totals: dict[str, int] = defaultdict(int)
    in_dram = False
    for line in lines:
        # Enter a dram0 section.
        if re.match(r"^\.dram0\.(data|bss)\b", line):
            in_dram = True
            continue
        # Exit on any new non-indented section that is not a dram0 section.
        if in_dram and re.match(r"^\.(?!dram0)", line):
            in_dram = False
        if not in_dram:
            continue
        # Contribution line: <whitespace> 0xADDR  0xSIZE  path/to/file
        # Symbol lines have only two tokens (addr + symbol name without '/').
        m = re.match(r"\s+0x[0-9a-fA-F]+\s+(0x[0-9a-fA-F]+)\s+(\S+)", line)
        if not m:
            continue
        size = int(m.group(1), 16)
        if size == 0:
            continue
        path = m.group(2).replace("\\", "/")
        # Skip pure symbol names (no path separator, no '.o'/'.a(' marker).
        if "/" not in path and ".o" not in path and ".a(" not in path:
            continue
        totals[path] += size
    return dict(totals)


def _parse_map_for_o(target_o: str) -> int:
    """Return static RAM bytes for a specific .o basename from the firmware map."""
    return sum(v for k, v in _load_dram_map().items() if k.endswith("/" + target_o))


def _ram_accounting() -> dict:
    """
    Categorise static RAM from the firmware map into 'our source' vs 'libraries'.
    Returns a dict with keys: total, our_total, lib_total, our_code (sorted list).
    Empty dict when no map file exists.
    """
    dram = _load_dram_map()
    if not dram:
        return {}
    our_code: dict[str, int] = defaultdict(int)
    lib_total = 0
    for path, size in dram.items():
        if "/src/" in path:
            key = "src/" + path.split("/src/", 1)[1]
            our_code[key] += size
        else:
            lib_total += size
    our_total = sum(our_code.values())
    return {
        "total": our_total + lib_total,
        "our_total": our_total,
        "lib_total": lib_total,
        "our_code": sorted(our_code.items(), key=lambda x: -x[1]),
    }


def parse_static_ram(src_file: Path | None) -> int:
    """Static RAM for a module: companion .cpp.o (header-only modules = 0)."""
    if src_file is None:
        return 0
    cpp = src_file.with_suffix(".cpp")
    return _parse_map_for_o(cpp.name + ".o") if cpp.exists() else 0


def parse_static_ram_file(path: Path) -> int:
    """Static RAM for any file path."""
    if path.suffix == ".cpp":
        return _parse_map_for_o(path.name + ".o")
    cpp = path.with_suffix(".cpp")
    return _parse_map_for_o(cpp.name + ".o") if cpp.exists() else 0


# ---------------------------------------------------------------------------
# Lifecycle method body extractor and memory/blocking scanners
# ---------------------------------------------------------------------------

def _extract_method_body(source: str, method: str) -> str:
    """Extract the body of `void method()` using brace counting."""
    m = re.search(
        rf"void\s+{re.escape(method)}\s*\(\s*\)\s*(?:override\s*)?(?:final\s*)?\{{",
        source,
    )
    if not m:
        return ""
    start = m.end()
    depth = 1
    i = start
    while i < len(source) and depth > 0:
        c = source[i]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
        i += 1
    return source[start : i - 1]


# Allocation patterns (setup / loop violations).
_ALLOC_PATTERNS = [
    ("new",              r"\bnew\s+\w"),
    ("malloc",           r"\bmalloc\s*\("),
    ("heap_caps_malloc", r"\bheap_caps_malloc\s*\("),
    ("psram_malloc",     r"\bpsram_malloc\s*\("),
]

# Free patterns (teardown).
_FREE_PATTERNS = [
    ("delete",          r"\bdelete\s+"),
    ("free",            r"\bfree\s*\("),
    ("heap_caps_free",  r"\bheap_caps_free\s*\("),
    ("psram_free",      r"\bpsram_free\s*\("),
]

# Blocking calls that must not appear in loop().
_BLOCKING_PATTERNS = [
    ("delay",      r"\bdelay\s*\("),
    ("vTaskDelay", r"\bvTaskDelay\s*\("),
    ("LOG_INFO",   r"\bLOG_INFO\s*\("),
    ("LOG_DEBUG",  r"\bLOG_DEBUG\s*\("),
]

# Each alloc keyword that requires a matching free keyword in teardown().
_ALLOC_TO_FREE = {
    "new":              "delete",
    "malloc":           "free",
    "heap_caps_malloc": "heap_caps_free",
    "psram_malloc":     "psram_free",
}


def _scan_patterns(body: str, patterns: list[tuple[str, str]]) -> list[str]:
    return [kw for kw, pat in patterns if re.search(pat, body)]


def _source_merged(paths: list[Path]) -> str:
    return "\n".join(p.read_text(errors="replace") for p in paths if p.exists())


def scan_lifecycle(source: str) -> dict:
    """
    Scan setup(), loop(), and teardown() bodies of a source string.
    Returns a dict with keys:
      heap_setup, heap_loop, blocking_loop, heap_teardown, leak_risk
    """
    setup_body    = _extract_method_body(source, "setup")
    loop_body     = _extract_method_body(source, "loop")
    teardown_body = _extract_method_body(source, "teardown")

    # Include body of allocate_() if setup() delegates to it.
    # Covers EffectsLayer/DriverLayer which call allocate_() from setup().
    if re.search(r'\ballocate_\s*\(\s*\)', setup_body):
        helper_body = _extract_method_body(source, "allocate_")
        if helper_body:
            setup_body = setup_body + "\n" + helper_body

    heap_setup    = _scan_patterns(setup_body,    _ALLOC_PATTERNS)
    heap_loop     = _scan_patterns(loop_body,     _ALLOC_PATTERNS)
    blocking_loop = _scan_patterns(loop_body,     _BLOCKING_PATTERNS)
    heap_teardown = _scan_patterns(teardown_body, _FREE_PATTERNS)

    # Leak risk: any alloc in setup with no matching free in teardown.
    teardown_free_kws = set(heap_teardown)
    leak = [
        alloc for alloc in heap_setup
        if _ALLOC_TO_FREE.get(alloc) not in teardown_free_kws
    ]

    return {
        "heap_setup":    ", ".join(heap_setup),
        "heap_loop":     ", ".join(heap_loop),
        "blocking_loop": ", ".join(blocking_loop),
        "leak_risk":     ", ".join(leak),
    }


def scan_lifecycle_file(src_file: Path | None) -> dict:
    """scan_lifecycle for a single source file (module .h)."""
    empty = {"heap_setup": "", "heap_loop": "", "blocking_loop": "", "leak_risk": ""}
    if src_file is None or not src_file.exists():
        return empty
    return scan_lifecycle(src_file.read_text(errors="replace"))


def scan_lifecycle_merged(h_path: Path, cpp_path: Path) -> dict:
    """scan_lifecycle across a merged .h + .cpp pair (core files)."""
    return scan_lifecycle(_source_merged([h_path, cpp_path]))


# ---------------------------------------------------------------------------
# classSize and category via test binary
# ---------------------------------------------------------------------------

def get_module_data() -> tuple[dict[str, int], dict[str, str], dict[str, int], dict[str, int]]:
    """
    Run the test binary and return (module_sizes, categories, core_sizes, runtime_sizes).
    module_sizes:  TypeName  -> classSize bytes     (from CLASSSIZE lines)
    categories:    TypeName  -> category string     (from CATEGORY lines)
    core_sizes:    ClassName -> sizeof bytes        (from CORESIZE lines)
    runtime_sizes: TypeName  -> baseHeapUsage bytes (from RUNTIMESIZE lines)
    """
    for bin_path in _TESTS_BINS:
        if bin_path.exists():
            try:
                result = subprocess.run(
                    [str(bin_path), "-tc=techdebt*"],
                    capture_output=True, text=True, timeout=30,
                )
                module_sizes: dict[str, int] = {}
                categories: dict[str, str] = {}
                core_sizes: dict[str, int] = {}
                runtime_sizes: dict[str, int] = {}
                for line in (result.stdout + result.stderr).splitlines():
                    m = re.match(r"CLASSSIZE\s+(\S+)\s+(\d+)", line)
                    if m:
                        module_sizes[m.group(1)] = int(m.group(2))
                    m = re.match(r"RUNTIMESIZE\s+(\S+)\s+(\d+)", line)
                    if m:
                        runtime_sizes[m.group(1)] = int(m.group(2))
                    m = re.match(r"CATEGORY\s+(\S+)\s+(.*)", line)
                    if m:
                        categories[m.group(1)] = m.group(2).strip()
                    m = re.match(r"CORESIZE\s+(\S+)\s+(\d+)", line)
                    if m:
                        core_sizes[m.group(1)] = int(m.group(2))
                if module_sizes:
                    return module_sizes, categories, core_sizes, runtime_sizes
            except Exception:
                pass
    return {}, {}, {}, {}


# ---------------------------------------------------------------------------
# Core infrastructure rows
# ---------------------------------------------------------------------------

def collect_core_rows(core_sizes: dict[str, int]) -> list[dict]:
    """Collect lizard + static RAM + classSize + loop violations for src/core/ files."""
    rows = []
    seen: set[str] = set()
    for path in sorted(CORE_DIR.iterdir()):
        if path.suffix not in (".h", ".cpp"):
            continue
        stem = path.stem
        if stem in seen:
            continue
        seen.add(stem)

        h_path = path if path.suffix == ".h" else path.with_suffix(".h")
        cpp_path = path if path.suffix == ".cpp" else path.with_suffix(".cpp")

        liz_h = run_lizard(h_path) if h_path.exists() else {"loc": 0, "functions": 0, "max_cc": 0}
        liz_cpp = run_lizard(cpp_path) if cpp_path.exists() else {"loc": 0, "functions": 0, "max_cc": 0}

        total_loc = liz_h["loc"] + liz_cpp["loc"]
        total_fns = liz_h["functions"] + liz_cpp["functions"]
        max_cc = max(liz_h["max_cc"], liz_cpp["max_cc"])

        if total_loc == 0 and total_fns == 0:
            continue

        static_ram = parse_static_ram_file(cpp_path) if cpp_path.exists() else 0
        lc = scan_lifecycle_merged(h_path, cpp_path)

        class_name = _CORE_CLASS_NAME.get(stem)
        class_size: int | None = core_sizes.get(class_name) if class_name else None

        rows.append({
            "stem": stem,
            "h": h_path.exists(),
            "cpp": cpp_path.exists(),
            "loc": total_loc,
            "functions": total_fns,
            "max_cc": max_cc,
            "static_ram": static_ram,
            "class_size": class_size,
            **lc,
        })

    rows.sort(key=lambda r: (-r["loc"]))
    return rows


# ---------------------------------------------------------------------------
# Notable findings (auto-generated summary bullets)
# ---------------------------------------------------------------------------

def generate_findings(module_rows: list[dict], core_rows: list[dict]) -> list[str]:
    """Return a list of notable-finding strings for the summary section."""
    findings = []

    # Large classSize modules (red threshold).
    large = [(r["type"], r["class_size"]) for r in module_rows if r["class_size"] > RED_CLASS_SIZE]
    if large:
        names = ", ".join(f"**{t}** ({s} B)" for t, s in sorted(large, key=lambda x: -x[1]))
        findings.append(
            f"Large instance size: {names} — likely contain fixed char[] buffers."
        )

    # Heap-in-loop violations.
    heap_mods = [r["type"] for r in module_rows if r["heap_loop"]]
    if heap_mods:
        names = ", ".join(f"**{t}**" for t in heap_mods)
        findings.append(
            f"Heap allocation in loop(): {names} — conditional `psram_malloc` on geometry "
            f"resize (intentional, not a per-tick alloc)."
        )

    # High-CC core files (above amber).
    complex_core = [(r["stem"], r["max_cc"]) for r in core_rows if r["max_cc"] > AMBER_CC]
    if complex_core:
        names = ", ".join(f"**{s}** (CC {cc})" for s, cc in sorted(complex_core, key=lambda x: -x[1]))
        findings.append(
            f"High cyclomatic complexity in core: {names}."
        )

    # Large core files (above amber LOC).
    large_core = [(r["stem"], r["loc"]) for r in core_rows if r["loc"] > AMBER_LOC]
    if large_core:
        names = ", ".join(f"**{s}** ({loc} LOC)" for s, loc in sorted(large_core, key=lambda x: -x[1]))
        findings.append(
            f"Large core files (candidates for future splitting): {names}."
        )

    # Layer buffer note.
    findings.append(
        "Layer buffer PSRAM allocations (`EffectsLayer`, `DriverLayer`) are runtime-sized: "
        "byte count is not shown statically. See Heap setup column for allocation presence."
    )

    return findings


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main() -> int:
    sizes, categories, core_sizes, runtime_sizes = get_module_data()

    if not sizes:
        print(
            "WARNING: no classSize data — build the PC test binary first:\n"
            "  uv run deploy/build.py -target pc",
            file=sys.stderr,
        )
        type_names: list[str] = []
        for src_root in SRC_ROOTS:
            for path in sorted(src_root.rglob("*.h")):
                try:
                    text = path.read_text(errors="replace")
                    for m in re.finditer(r"\bclass\s+(\w+Module)\s*[:{(]", text):
                        type_names.append(m.group(1))
                except OSError:
                    pass
        type_names = sorted(set(type_names))
    else:
        type_names = sorted(sizes.keys())

    module_rows: list[dict] = []
    ci_violations: list[str] = []

    for type_name in type_names:
        src_file = find_source_file(type_name)
        liz = run_lizard(src_file) if src_file else {"loc": 0, "functions": 0, "max_cc": 0}
        static_ram = parse_static_ram(src_file)
        class_size = sizes.get(type_name, 0)
        runtime_size = runtime_sizes.get(type_name, 0)
        category = categories.get(type_name, "")
        lc = scan_lifecycle_file(src_file)

        for value, threshold, label in [
            (liz["loc"], CI_MAX_LOC, f"{type_name}: LOC {liz['loc']} > {CI_MAX_LOC}"),
            (liz["max_cc"], CI_MAX_CC, f"{type_name}: max CC {liz['max_cc']} > {CI_MAX_CC}"),
            (static_ram, CI_MAX_STATIC_RAM, f"{type_name}: static RAM {static_ram} B > {CI_MAX_STATIC_RAM} B"),
        ]:
            if value > threshold:
                ci_violations.append(label)

        module_rows.append({
            "type": type_name,
            "category": category,
            "loc": liz["loc"],
            "functions": liz["functions"],
            "max_cc": liz["max_cc"],
            "static_ram": static_ram,
            "class_size": class_size,
            "runtime_size": runtime_size,
            **lc,
        })

    core_rows = collect_core_rows(core_sizes)
    for r in core_rows:
        if r["loc"] > CI_MAX_LOC_CORE:
            ci_violations.append(f"core/{r['stem']}: LOC {r['loc']} > {CI_MAX_LOC_CORE}")
        if r["max_cc"] > CI_MAX_CC_CORE:
            ci_violations.append(f"core/{r['stem']}: max CC {r['max_cc']} > {CI_MAX_CC_CORE}")
        if r["static_ram"] > CI_MAX_STATIC_RAM_CORE:
            ci_violations.append(f"core/{r['stem']}: static RAM {r['static_ram']} B > {CI_MAX_STATIC_RAM_CORE} B")

    findings = generate_findings(module_rows, core_rows)
    _write_markdown(module_rows, core_rows, ci_violations, findings)
    total = len(module_rows) + len(core_rows)
    print(f"Wrote {OUT_FILE} ({total} entries, {len(ci_violations)} CI violation(s))")

    if ci_violations:
        print("\nCI threshold violations:", file=sys.stderr)
        for v in ci_violations:
            print(f"  {v}", file=sys.stderr)
        return 1
    return 0


# ---------------------------------------------------------------------------
# Markdown writer
# ---------------------------------------------------------------------------

def _write_markdown(
    module_rows: list[dict],
    core_rows: list[dict],
    ci_violations: list[str],
    findings: list[str],
) -> None:
    import datetime

    now = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    lines = [
        "# Code Analysis",
        "",
        "> Auto-generated by `deploy/codeanalysis.py`. Do not edit manually.",
        f"> Generated: {now}",
        "",
    ]

    if ci_violations:
        lines.append("> **CI FAILURES (build blocked):**")
        for v in ci_violations:
            lines.append(f"> - {v}")
        lines.append("")

    # Column descriptions
    lines += [
        "## Column Descriptions",
        "",
        "| Column | What it measures | 🟡 amber threshold | 🔴 red / CI-fail threshold |",
        "|--------|-----------------|-------------------|---------------------------|",
        f"| **LOC** | Non-comment lines of code (`lizard` NLOC) | > {AMBER_LOC} | > {CI_MAX_LOC} (modules), > {CI_MAX_LOC_CORE} (core) |",
        "| **Fns** | Number of functions / methods | | |",
        f"| **Max CC** | Highest cyclomatic complexity across all functions | > {AMBER_CC} | > {CI_MAX_CC} (modules), > {CI_MAX_CC_CORE} (core) |",
        f"| **Static RAM** | BSS + data bytes from `firmware.map`; non-zero means a static/global member exists | > 0 | > {CI_MAX_STATIC_RAM} B (modules), > {CI_MAX_STATIC_RAM_CORE} B (core) |",
        f"| **classSize** | `sizeof(Derived)` via CRTP: true heap cost per module instance | > {AMBER_CLASS_SIZE} B | > {RED_CLASS_SIZE} B |",
        f"| **Runtime** | `baseHeapUsage()`: classSize + controls[] heap array + pendingProps_ doc. Test binary measures fresh instances (no setup called), so this equals classSize at zero controls; each registered control adds ~64 B at runtime. | > {AMBER_RUNTIME} B | > {RED_RUNTIME} B |",
        "| **Heap setup** | Allocation patterns (`new`, `malloc`, `psram_malloc`, etc.) detected in `setup()` and private helpers (`allocate_()`) | | any |",
        "| **Heap loop** | Allocation patterns detected in `loop()` body (must not allocate per tick) | | any |",
        "| **Blocking** | Blocking calls (`delay`, `vTaskDelay`, `LOG_INFO`, `LOG_DEBUG`) in `loop()` body | | any |",
        "| **Leak?** | Alloc keyword found in `setup()` with no matching free in `teardown()` | | any |",
        "",
        "> **Layer buffer allocations** (e.g. `EffectsLayer`, `DriverLayer`) appear in Heap setup as",
        "> `psram_malloc (via allocate_())` — byte count is runtime-determined and not shown statically.",
        "",
    ]

    # RAG legend
    lines += [
        "## Legend",
        "",
        "| Indicator | Meaning |",
        "|-----------|---------|",
        f"| 🟢 | Within aspirational target (LOC <= {AMBER_LOC}, CC <= {AMBER_CC}) |",
        "| 🟡 | Above aspirational but within CI threshold |",
        "| 🔴 | Exceeds CI threshold (fails build) |",
        "",
    ]

    # RAM Accounting (only when firmware.map is present)
    acct = _ram_accounting()
    if acct:
        pct_our = 100 * acct["our_total"] // acct["total"] if acct["total"] else 0
        pct_lib = 100 * acct["lib_total"] // acct["total"] if acct["total"] else 0
        lines += [
            "## RAM Accounting",
            "",
            f"Total `.dram0.data` + `.dram0.bss`: **{acct['total']:,} B** "
            f"(from `firmware.map`; matches PlatformIO RAM report).",
            "",
            "| Origin | Bytes | Share |",
            "|--------|------:|------:|",
            f"| Our source (`src/`) | {acct['our_total']:,} | {pct_our}% |",
            f"| External libraries (ESP-IDF, WiFi, BT, lwIP, ...) | {acct['lib_total']:,} | {pct_lib}% |",
            "",
            "**Our source breakdown:**",
            "",
            "| File | Bytes |",
            "|------|------:|",
        ]
        for path, sz in acct["our_code"]:
            lines.append(f"| `{path}` | {sz:,} |")
        lines += [
            "",
            "> External library RAM is not directly reducible without disabling features "
            "(e.g. `CONFIG_BT_ENABLED=n` saves ~4,600 B). "
            "The only meaningful reduction within our control is the Logger ring buffer.",
            "",
        ]

    # Notable findings
    if findings:
        lines += ["## Notable Findings", ""]
        for f in findings:
            lines.append(f"- {f}")
        lines.append("")

    # Core Infrastructure (on top, before module categories)
    if core_rows:
        lines += [
            "## Core Infrastructure",
            "",
            _TABLE_HDR,
            _TABLE_SEP,
        ]
        for r in core_rows:
            parts = []
            if r["h"]:
                parts.append(".h")
            if r["cpp"]:
                parts.append(".cpp")
            ext_label = "+".join(parts)
            name = f"`{r['stem']}` ({ext_label})"
            lines.append(
                f"| {name} | {_cell_loc(r['loc'], core=True)} | {r['functions']}"
                f" | {_cell_cc(r['max_cc'], core=True)} | {_cell_ram(r['static_ram'], core=True)}"
                f" | {_cell_size(r['class_size'])} | {_cell_runtime(r.get('runtime_size'))}"
                f" | {_cell_violation(r['heap_setup'])} | {_cell_violation(r['heap_loop'])}"
                f" | {_cell_violation(r['blocking_loop'])} | {_cell_violation(r['leak_risk'])} |"
            )
        lines.append("")

    # Module category sections
    by_cat: dict[str, list[dict]] = {}
    for r in module_rows:
        by_cat.setdefault(r["category"], []).append(r)

    for cat in _CATEGORY_ORDER:
        if cat not in by_cat:
            continue
        cat_rows = sorted(by_cat[cat], key=lambda r: -r["loc"])
        title = _CATEGORY_TITLES.get(cat, cat.title())
        lines += [
            f"## {title}",
            "",
            _TABLE_HDR,
            _TABLE_SEP,
        ]
        for r in cat_rows:
            lines.append(
                f"| {r['type']} | {_cell_loc(r['loc'])} | {r['functions']}"
                f" | {_cell_cc(r['max_cc'])} | {_cell_ram(r['static_ram'])}"
                f" | {_cell_size(r['class_size'])} | {_cell_runtime(r.get('runtime_size'))}"
                f" | {_cell_violation(r['heap_setup'])} | {_cell_violation(r['heap_loop'])}"
                f" | {_cell_violation(r['blocking_loop'])} | {_cell_violation(r['leak_risk'])} |"
            )
        lines.append("")

    OUT_FILE.parent.mkdir(parents=True, exist_ok=True)
    OUT_FILE.write_text("\n".join(lines), encoding="utf-8")


if __name__ == "__main__":
    sys.exit(main())
