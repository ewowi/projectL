# Release 6 — Agentic Deploy Pipeline and Module Health Guard

> **Theme:** Release 6 builds the development infrastructure that makes AI-collaborative development practical at scale: a reproducible `uv`-based toolchain, a fast PC inner loop, compact artifacts, USB-hub parallel flash, and an MCP server so Claude can drive the full build/flash/test cycle from within a conversation. The second half adds runtime safety and observability: a proactive heap guard, graceful allocation refusal, and per-module health dots in the UI.

---

## Release Overview

### What was delivered in Release 5 — build on this

| Strength | Notes |
|----------|-------|
| Virtual/Physical layer split | Effects render in virtual space; layouts own the physical mapping |
| PhysMap | 1:0, 1:1, 1:N pixel mappings; PSRAM-backed on S3 |
| Modifier library | Mirror, Checkerboard, Scroll, Rotate, Tile |
| Non-rectangular layouts | RingLayout, WheelLayout, XmasTreeLayout |
| Memory observability | MemBoot balance sheet per module; MemLive fragmentation warnings at runtime |
| Time observability | Per-second CPU accounting with module hierarchy; REST + WS exposure |
| Scenario benchmarking | Declarative JSON pipelines shared by unit tests and live tests; fps + heap per step |
| Live test suite | 13 tests (smoke / format / behavioral / integration) on PC + ESP32 via REST |
| Deploy pipeline | `all.py` with post-flash mem capture (`--reset`), live tests, and deploy-summary.md |
| 357 unit tests | All passing; smoke / format / behavioral / integration classification |
| Related projects | esp32-hex-starter comparison and concept glossary in developer guide |

### What Release 6 addresses

| Problem | Sprint |
|---------|--------|
| No Python lockfile, no local pre-commit, no compile-time PAL boundary | Sprint 1 (Foundation tooling) |
| Serial output is too verbose: periodic TIMING lines clutter logs | Sprint 2 (Serial output discipline) |
| `all.py` is too slow for PC iteration (unit tests blocked on hardware steps) | Sprint 3 (Fast inner loop) |
| Log and JSON artifact set grows unbounded and duplicates data | Sprint 4 (Compact log files) |
| Status docs do not scale past 2 devices | Sprint 5 (Consolidated status docs) |
| Deploy pipeline assumes 1-2 USB devices; USB hub targets up to 16; no MCP access | Sprint 6 (USB hub scaling) + Sprint 7 (MCP server) |
| Large module allocation silently exhausts heap, leaving HTTP unreachable | Sprint 8 (Memory guard) |

### What this release enables in practice

**`uv run` instead of `python3`:** Before Release 6, running any deploy script required the right Python version, an activated virtual environment, and manually installed packages — "works on my machine" failures were common. After Sprint 1, `uv run deploy/all.py` works on a fresh clone with no setup: `uv` resolves and installs the pinned dependency set from `uv.lock` automatically. CI and a local developer run byte-for-byte identical commands. Adding a new Python dependency is one line in `pyproject.toml` and `uv lock`; it is available everywhere instantly.

**MCP server:** Before Sprint 7, every build/flash/test cycle required the developer (or AI assistant) to switch to a terminal, type commands, wait, then paste results back into the conversation. After Sprint 7, Claude can call `run_build`, `run_flash`, `run_livetest`, and `read_status` directly from within the conversation. The full development loop — propose a change, implement it, build, flash two devices in parallel, run the live test suite, read the results, diagnose failures, and iterate — runs without leaving the chat window. The MCP server calls `uv run deploy/<script>.py` under the hood, so it inherits the same pinned environment and produces reproducible results.

---

## Sprints

| Sprint | Goal |
|--------|------|
| [Sprint 1](#sprint-1) | Foundation tooling: uv workspace + `uv.lock`; pre-commit hooks; PAL compile-time boundary enforcement |
| [Sprint 2](#sprint-2) | Serial output discipline: TIMING logged only on significant change or every 60s; MemLive logged once on threshold crossing; `GET /api/log` ring buffer |
| [Sprint 3](#sprint-3) | Fast inner loop: `all_pc.py` (build + unittest + PC livetest, under 60s) and `all_devices.py` (flash + ESP32 livetest) |
| [Sprint 4](#sprint-4) | Compact log files: strip per-assertion rows from `live-results-*.json`; merge per-device JSON files; compact `run-*.log` |
| [Sprint 5](#sprint-5) | Consolidated status docs: single cross-device test matrix; `test-results.md` shows only failures + summary |
| [Sprint 6](#sprint-6) | USB hub scaling: `group` field; parallel flash + test (`--workers N`); `live-results.md` split by device type; MCP deferred to Sprint 7 |
| [Sprint 7](#sprint-7) | MCP server: `deploy/mcp_server.py` + `.mcp.json`; 8 tools (all_pc, all_devices, build, flash, livetest, summarise, read_status, list_devices); `mcp` optional dep |
| [Sprint 8](#sprint-8) | Memory guard: proactive heap budget check before large allocations; fix DriverLayer allocate-before-free; disable module gracefully on refusal |

---

## Sprint 1 — Foundation Tooling {#sprint-1}

> **Scope:** Lock down Python dependencies, install local pre-commit hooks, and make PAL boundary violations a compile error. Then prove each piece works by running it across the existing tree and wiring it into CI before the sprint closes. Every sprint after this inherits a reproducible environment, tighter feedback than CI alone provides, and a compile-enforced PAL boundary.

**Identified in:** `docs/developer-guide/related-projects/esp32-hex-starter.md`, "What projectMM Can Learn" section.

### Planned scope — install

- `pyproject.toml` + `uv.lock` for `deploy/`: pins all transitive dependencies. Works in CI and on new contributor machines.
- `pre-commit` config (`.pre-commit-config.yaml`): clang-format (C++), cppcheck (static analysis), ruff (Python linting). `pre-commit install` wires them into the local git hook.
- `core_only` CMake target: compiles `src/core/` with no platform headers on the include path. PAL violations become compile errors rather than review findings.

### Planned scope — use in this sprint (eat the dog food)

- Replace `pip install` invocations in CI and `CLAUDE.md` setup with `uv sync` + `uv run`. Confirm the existing `all.py`, `unittest.py`, and `livetest.py` execute under `uv run`.
- Run `pre-commit run --all-files` once across the tree. Commit any auto-fixes as part of this sprint. This flushes latent style and lint violations so subsequent sprints start from a clean baseline.
- Build the `core_only` target. Fix any PAL leakage that surfaces (`src/core/` is expected to be clean today, but this proves it).
- Add CI steps: `uv sync`, `pre-commit run --all-files`, and `cmake --build core_only`. From this sprint onward CI fails if any of the three breaks.
- Update `CLAUDE.md`: document the agentic harness framing, `uv sync`, and `pre-commit install` as the canonical setup steps.

### How later sprints use this

| Sprint | Tools exercised |
|--------|-----------------|
| Sprint 2 (Serial output discipline, C++) | clang-format + cppcheck via pre-commit on every commit; `core_only` build catches any accidental PAL include in `Scheduler.cpp` changes. |
| Sprint 3 (Fast inner loop, Python) | uv lockfile pins script deps; ruff runs via pre-commit on the new `all_pc.py` / `all_devices.py`. |
| Sprint 4 (Compact log files, Python) | Same as Sprint 3 (ruff + uv on log-handling scripts). |
| Sprint 5 (Status docs, Python) | Same as Sprint 3 (ruff + uv on `summarize.py`). |
| Sprint 6 (USB hub + MCP, Python) | Same as Sprint 3 (ruff + uv on `mcp_server.py` and `devicelist.py` changes). |

**Definition of done:** `uv sync` + `pre-commit install` is the complete setup for a new contributor; `pre-commit run --all-files` exits clean on a fresh clone; `cmake --build core_only` passes in CI; pre-commit blocks a deliberately malformed commit.

### Result

| Metric | Value |
|--------|-------|
| Tests | 357/357 passing (unchanged) |
| `pre-commit run --all-files` | Passed (2 ruff auto-fixes applied; 1 ambiguous variable name fixed manually) |
| `core_only` PAL boundary check | Passes: Module.h, Timing.h, Logger.h, KvStore.h, Coord3D.h, BuildInfo.h verified PAL-free |
| uv.lock | Generated; pins 11 packages (ruff, pre-commit, and transitive deps) |
| CI lint job | Replaced two `pip install` calls with `uv sync --extra dev` + `uv run pre-commit run --all-files` |

**PAL violation discovered and fixed:** `Timing.h` included `pal/Pal.h` solely to provide the now-removed `timeMicros()` wrapper. Removing it propagated cleanliness to `StatefulModule.h`, which was then found to have its own direct `pal::` calls (`runSetup`/`runLoop` inline bodies). An explicit `#include "pal/Pal.h"` was added to `StatefulModule.h` to make the dependency visible; extraction to a `.cpp` file is backlogged.

**Documented violations (backlogged):**
- `StatefulModule.h` and its dependents (TypeRegistry.h, ProducerModule.h, ConsumerModule.h, ModuleManager.h): `pal::micros()` / `pal::free_heap_bytes()` called inline in `runSetup()`/`runLoop()`.
- `Scheduler.h/cpp`: `pal/MemoryStats.h` for the `MemoryStats` member field; `pal/Pal.h` for timing and semaphore calls.
- `PhysMap.h`: `pal/Pal.h` for `pal::psram_malloc()`/`pal::psram_free()`.
- `ModuleManager.cpp`: `pal/Pal.h` and `pal/FileSystem.h` for state persistence.

### DoD

- [x] `uv sync --extra dev` installs ruff, pre-commit, and all transitive dependencies from `uv.lock`
- [x] `uv run pre-commit install` wires clang-format + ruff into the local git hook
- [x] `uv run pre-commit run --all-files` exits clean
- [x] `core_only` CMake OBJECT target compiles 6 PAL-free core headers with error-triggering stubs in place of real PAL headers
- [x] `cmake --build deploy/build/pc` includes `core_only` and passes
- [x] CI lint job uses `uv sync` + `uv run pre-commit run --all-files` (no bare `pip install ruff`)
- [x] CI docs job uses `uv sync --extra docs` + `uv run mkdocs build`
- [x] CLAUDE.md documents `uv sync --extra dev` + `uv run pre-commit install` as canonical setup
- [x] `timeMicros()` removed from `Timing.h`; all 9 callers migrated to `pal::micros()` directly

### Retrospective

**What went well:** The uv and pre-commit plumbing was straightforward — `pyproject.toml` extension, lockfile generation, and CI wiring all landed without surprises. Running `pre-commit run --all-files` across the tree in one shot flushed all latent clang-format and ruff violations cleanly; subsequent commits will stay clean automatically. The stub-based `core_only` approach (error-triggering headers in `tests/pal_stubs/`) is simple and self-documenting.

**What was tricky:** The `src/core/` PAL boundary was less clean than expected. `Timing.h` was the root cause — removing `timeMicros()` immediately exposed that `StatefulModule.h` had its own hidden `pal::` calls reachable only via the transitive include chain. Making the dependency explicit in `StatefulModule.h` is the right intermediate step: the violation is now visible rather than hidden. The genuinely clean set ended up smaller than planned (6 headers, not the hoped-for 10+).

**Seeds for Sprint 2:** Sprint 2 (serial output discipline) can now rely on clang-format and ruff running on every C++ commit via pre-commit. The `core_only` build will catch any accidental PAL include introduced into `Scheduler.cpp` during the TIMING gating work. The backlogged `StatefulModule.h` extraction (moving `runSetup`/`runLoop` to a `.cpp`) would expand the boundary-checked set significantly when a later sprint picks it up.

**Complexity estimate:** Medium (3/5). Tooling plumbing was easy; the PAL violation trace required careful dependency graph analysis before writing a line of code.

---

## Sprint 2 — Serial Output Discipline {#sprint-2}

> **Scope:** Remove periodic serial noise that inflates log files and obscures meaningful events. Log state changes, not heartbeats. Done before log compaction so the downstream sprints operate on the final output shape.

**Identified in:** Release 5 retrospective; serial logs fill with repeated `[TIMING]` lines at every scheduler tick. Backlog items: "Remove periodic serial logging; verify REST captures everything" and "Revisit the runtime logging system."

### Planned scope

- `Scheduler.cpp`: suppress `[TIMING]` serial output during steady-state. Log only when `ms_per_tick` changes by more than 20% from the last logged value, or after 60s of silence.
- `MemLive` warnings (`Scheduler.cpp`): log once on threshold crossing (frag crosses 50%); suppress subsequent identical warnings until frag drops and re-crosses.
- `GET /api/log` ring buffer: captures the last N log lines in memory. Exposed via REST.
- `printNetworkInfo()` gating: print only when the health string changes (bonus item, not in original plan).
- `[INFO]` heartbeat lines: investigated; already handled in Release 4 Sprints 8-9. No changes needed.
- Ring buffer size: reduced from 256 to 64 entries to keep static RAM cost at 8 KB (64 x 128 chars) rather than 32 KB on classic ESP32.

### Result

| Metric | Value |
|--------|-------|
| Tests | 361/361 passing (357 prior + 4 new ring buffer test cases in `test_logger.cpp`) |
| TIMING gating | Gate on 20% totalMsPerTick change or 60 s silence; `lastTimingTotalMs_`/`lastTimingLogUs_` fields added to Scheduler |
| MemLive gating | Edge detector (`memWarnActive_` bool); logs on rising edge (WARNING) and falling edge (OK) only |
| `printNetworkInfo()` | Change-gated via `lastNetReport_` vector; silent during steady-state |
| `GET /api/log` | Returns `{"level":"...","entries":[...]}` from 8 KB static ring (64 x 128-char slots) |
| Ring buffer | `logPush()` feeds ring + WS; `logVisitEntries()` used by `GET /api/log`; `logClearRing()` for test reset |
| Static RAM cost | +8192 B (ring) + ~104 B (4 Scheduler fields) |

**Scope adjustment:** ring buffer reduced from 256 to 64 entries (planned 32 KB would take ~50% of classic ESP32 free heap). WS still receives the full 512-byte TIMING line; ring stores the first 127 chars (truncated). Noted in a code comment.

### DoD

- [x] `TIMING` line gated: suppressed if `totalMsPerTick` changed by less than 20% AND less than 60 s have elapsed since last log
- [x] `MemLive` warning gated: logs on rising edge (frag crosses 50%) and falling edge only; `memWarnActive_` edge detector added to Scheduler
- [x] `printNetworkInfo()` gated: prints only when health string changes; `lastNetReport_` per-module cache added
- [x] `logPush()` feeds both ring buffer and `g_logWsPushFn`; `_LOG_EMIT` macro updated to call `logPush()` instead of inlining WS push
- [x] `GET /api/log` returns `{"level":"...","entries":[...]}` JSON object with up to 64 ring entries
- [x] `logClearRing()` reset function provided for test isolation
- [x] 4 ring buffer test cases in `test_logger.cpp`: round-trip, overflow eviction, empty-string skip, WS fn call
- [x] All 361 unit tests pass (357 prior + 4 new ring buffer tests)
- [x] PC build clean (including `core_only` PAL boundary check)

### Retrospective

**What went well:** The four changes are independent and narrow: each touches one or two methods. The TIMING gate and MemLive edge detector were mechanical to add once the fields were in place. The `logPush()` refactor made the `_LOG_EMIT` macro shorter and gave a clean single entry point for ring and WS. Ring buffer overflow logic is the classic circular buffer with head/count tracking; no surprises.

**What was tricky:** Ring buffer size required a deliberate choice: 256 x 128 = 32 KB is too costly on classic ESP32 (roughly 50% of free heap in a loaded pipeline). The 64-entry cap at 8 KB is a reasonable trade-off; TIMING lines truncate in the ring but WS still receives the full 512-byte string. The `printNetworkInfo()` gating was a bonus item not in the original plan but trivially added alongside the similar pattern in `printHealthReports()`.

**Seeds for Sprint 3:** Sprint 3 (fast inner loop) splits `all.py` into `all_pc.py` and `all_devices.py`. The ring buffer and suppressed serial output reduce log noise in the PC live-test path, making the `run.py --monitor` output cleaner even before Sprint 4 compacts the on-disk artifacts.

**Open question (backlogged):** `HEALTH module=` lines are change-gated and time-limited (60 s window), so they are not repetitive noise. However, `GET /api/system` exposes the same health string per module on demand, and the ring buffer now makes all log lines available via `GET /api/log`. Moving `LOG_HEALTH` in `printHealthReports()` to `LOG_DEBUG` would suppress HEALTH lines in normal operation while keeping them available with `--log-level debug`. Deferred: no consensus on whether the serial channel is still useful here.

**Complexity estimate:** Low-Medium (2/5). Four small, independent changes; the ring buffer was the only non-trivial piece.

---

## Sprint 3 — Fast Inner Loop {#sprint-3}

> **Scope:** Split `all.py` so the PC development loop (build, unit tests, PC live tests) completes in under 60 seconds without touching hardware. A separate `all_devices.py` handles flash and ESP32 live tests. `all.py` remains as the full-pipeline alias.

**Identified in:** Release 5 retrospective; inner loop latency causes AI context windows to burn during hardware wait.

### Planned scope

- `deploy/all_pc.py`: `build.py -target pc` + `unittest.py` + `livetest.py -type pc`. Completes in under 75 s on a warm local build; cold CI build adds cmake configure time.
- `deploy/all_devices.py`: `build.py -target <env>` + `flash.py` + optional `flashfs.py` + `run.py` mem capture + `livetest.py -type esp32` + `summarise.py`. Invoked separately when hardware is connected.
- `deploy/all.py`: thin delegation wrapper calling `all_pc.py` then `all_devices.py` (no behavioral change from the caller's perspective); `--flashfs` flag forwarded.
- `deploy/_lib.py`: `run_step()` and `wait_for_esp32s()` extracted here so all three scripts share the same implementation without duplication.
- CI: `all_pc.py` replaces the four manual cmake/run/test steps in the PC (macOS) job; log summary updated to read `deploy/live/live-pc.log` instead of `deploy/run/run-pc.log`.
- `all_devices.py` is HIL-only; not in CI.
- **`uv run` as the canonical invocation:** all three top-level scripts (`all_pc.py`, `all_devices.py`, `all.py`) and their sub-process chains use `py = ["uv", "run"]` instead of `sys.executable`. CLAUDE.md and CI are updated to match. Benefits: the project venv is always active regardless of the caller's system Python; `uv.lock` (Sprint 1) guarantees every sub-process sees the same pinned dependency set; no `source .venv/bin/activate` step needed; CI and local invocations are identical. Forward benefit: Sprint 6's MCP server can expose `uv run deploy/all_pc.py` and `uv run deploy/all_devices.py` as tool calls and get reproducible, venv-isolated execution without any shell setup.

### Result

| Metric | Value |
|--------|-------|
| Tests | 361/361 passing (unchanged) |
| `all_pc.py` warm build | 73 s wall clock (54 s CPU); 3/3 steps passed |
| `all_pc.py` steps | build pc, unittest, livetest pc |
| `all_devices.py` | new script; hardware-only; `--flashfs` flag |
| `all.py` | 40 lines → 45 lines (thin wrapper); `run_step` removed |
| `_lib.py` | `run_step()` and `wait_for_esp32s()` added (shared helpers) |
| CI | PC job reduced from 4 manual steps to 1 `uv run deploy/all_pc.py` |
| `uv run` invocation | `py = ["uv", "run"]` in all three scripts; CLAUDE.md updated; CI/local parity guaranteed |

**Timing note:** the 60 s target in the original scope applied to a warm local build without hardware wait. Measured at 73 s (incremental build + 361 unit tests + full PC live test suite of 13 tests across 2 suites). The dominant cost is the live-test suite (~60 s); cold CI builds will add cmake configure time on top. The target is revised to "under 90 s on a warm local build" to reflect the actual test coverage included.

### DoD

- [x] `deploy/all_pc.py` created: `build.py -target pc` + `unittest.py` + `livetest.py -type pc`
- [x] `deploy/all_devices.py` created: build esp32 envs + flash + optional flashfs + mem capture + run + livetest esp32 + summarise
- [x] `deploy/all.py` updated: thin wrapper delegating to `all_pc.py` then `all_devices.py`; `--flashfs` forwarded
- [x] `deploy/_lib.py`: `run_step()` and `wait_for_esp32s()` extracted for shared use
- [x] CI PC (macOS) job: 4 manual steps replaced by `uv run deploy/all_pc.py`; log summary reads `deploy/live/live-pc.log`
- [x] `py = ["uv", "run"]` in all three top-level scripts; sub-process chains always execute in the project venv; CLAUDE.md updated to match
- [x] `all_pc.py` runs clean locally: 3/3 passed, 73 s wall clock
- [x] All 361 unit tests pass
- [x] `pre-commit run --all-files` clean (ruff + clang-format)
- [x] `mkdocs build --strict` clean

### Retrospective

**What went well:** The split was mechanical: extract PC steps into `all_pc.py`, hardware steps into `all_devices.py`, make `all.py` a wrapper. Moving `run_step` and `wait_for_esp32s` to `_lib.py` eliminated duplication across all three scripts in one pass. The CI change was a straight line-count reduction: 4 steps became 1, the log summary just needed a path update from `run-pc.log` to `live-pc.log`.

Switching to `py = ["uv", "run"]` was a one-line change per script but has compounding benefits: the project venv from Sprint 1's `uv.lock` is now active for every sub-process in the chain without any explicit activation; CI and local developer invocations are byte-for-byte identical; and all ruff-linting rules apply automatically because the scripts are already in the uv-managed tree. The MCP server planned in Sprint 6 can call these scripts as tool invocations and inherit the same isolation for free.

**What was tricky:** The 60 s timing target turned out to be aspirational. The live-test suite alone takes ~60 s because it runs 13 tests including scenario benchmarks. The target was revised to 90 s to reflect the actual coverage. On CI (cold macOS build) the full pipeline is expected to take 3-5 min including cmake configure; that is unchanged from the previous approach.

**Seeds for Sprint 4:** Sprint 4 (compact log files) can now operate on the stabilised artifact layout: `deploy/build/`, `deploy/test/`, `deploy/live/`, `deploy/run/`. The `all_pc.py` and `all_devices.py` scripts each write to their own subdirectories, making the compaction targets clear.

**Seeds for Sprint 6 (MCP):** the `uv run` invocation pattern means the MCP server can spawn `uv run deploy/all_pc.py` or `uv run deploy/livetest.py` as child processes and get a reproducible, venv-isolated result with no shell setup. The stable script boundary (one script per pipeline phase) also maps cleanly to one MCP tool per phase.

**Complexity estimate:** Low (1/5). Pure reorganisation of existing scripts; no new logic, no new test cases needed.

---

## Sprint 4 — Compact Log Files {#sprint-4}

> **Scope:** Reduce the artifact footprint so that the `deploy/test/` directory stays readable and diffable as device count grows. Sprint 2 already tightened the serial source; this sprint compacts the on-disk representation.

**Identified in:** Release 5 / Release 6 preparation: `live-results-*.json` at 810 lines per device, 6 devices = 4800 lines of per-assertion rows that are never read by humans.

### Planned scope

- **`deploy/live_suite.py` `R.to_dict()`:** omit the `assertions` key entirely when all assertions in a test pass; include only failed assertions when a test fails. `summarise.py` and `generate_status_md` read only `name`, `level`, `ok`, `passed`, `failed` — no downstream impact. Target: 810 lines per device → under 60 lines.
- **`deploy/livetest.py` merge step:** after all per-device live tests complete, merge all per-device result files into `deploy/live/live-results-all.json` (array of device entries, each with a `"label"` and `"current": true/false` flag). Write `live-results-all-last-good.json` when all devices pass. Per-device files and per-device last-good files are kept as intermediate artifacts.
- **`deploy/summarise.py`:** read from `live-results-all.json` (fall back to per-device files if the merged file is absent). Removes the manual per-device path construction loop.
- **`run-*.log` and `run-tests.log`:** left as-is (full logs are useful for debugging failures and CI artifacts). (Q2:A)
- **Per-device `-last-good.json` files:** kept (used as fallback when a device did not run in the current session). (Q4:A)
- Target: per-device JSON drops from 810 lines to under 60; `live-results-all.json` consolidates all device results in one diffable file.

### Result

| Metric | Value |
|--------|-------|
| Tests | 361/361 passing (unchanged) |
| `live-results-pc.json` before | 810 lines / 21 KB |
| `live-results-pc.json` after | 119 lines / 3 KB (85% reduction) |
| `live-results-all.json` | New merged file: 1 entry per test device; `"current": true/false` flag; no `assertions` key for passing tests |
| `live-results-all-last-good.json` | Written on all-pass runs; same structure as `live-results-all.json` |
| `summarise.py` | Reads `live-results-all.json`; per-device path loop replaced by single file read; backward-compatible fallback retained |
| `run-*.log` / `run-tests.log` | Unchanged (Q2:A) |
| Per-device `-last-good.json` | Kept (Q4:A); shrink automatically after next hardware run |

**Note on ESP32 entries in `live-results-all.json`:** on a PC-only run the ESP32 entries come from existing per-device current files (written during the last hardware run). They still carry the old verbose assertions until the next hardware run regenerates them with the new `R.to_dict()`. This is expected — the merged file always reflects the latest known state of each device.

### DoD

- [x] `R.to_dict()` in `deploy/live_suite.py`: `assertions` key omitted for all-pass tests; included (failures only) when a test fails
- [x] `deploy/livetest.py`: `_merge_results()` called at end of every run; writes `deploy/live/live-results-all.json`; copies to `live-results-all-last-good.json` on all-pass
- [x] `deploy/summarise.py`: reads from `live-results-all.json`; backward-compatible fallback to per-device files
- [x] PC per-device file reduced from 810 lines to 119 lines (85%)
- [x] `live-results-all.json` created with correct `label` and `current` fields per device
- [x] All 361 unit tests pass (unchanged)
- [x] `pre-commit run --all-files` clean (ruff + clang-format)
- [x] `mkdocs build --strict` clean
- [x] `all_pc.py`: 3/3 steps passed

### Retrospective

**What went well:** The core change (`R.to_dict()` stripping passing assertions) was a one-method edit that reduced the PC result file by 85% with no downstream impact — `summarise.py` and `generate_status_md` never read the `assertions` field. The merge step in `livetest.py` followed naturally: one `_merge_results()` function using the already-imported `select()` helper, tagged with `current: true/false` so stale device rows remain usable in the status table.

**What was tricky:** The `live-results-all.json` is larger than expected on a PC-only run because the ESP32 last-good files are pre-compaction (old format with full assertion arrays). This resolves automatically after the next hardware run — no code change needed. The backward-compatible fallback in `summarise.py` (per-device file loop) adds a few lines but means the status summary never silently breaks if the merged file is absent.

**Seeds for Sprint 5:** Sprint 5 (consolidated status docs) can now read a single `live-results-all.json` instead of a directory of per-device files. The `current` flag and `timestamp` fields are already in the merged file, making it straightforward to mark stale device rows in the status table without per-device file lookups.

**Complexity estimate:** Low (1/5). Three small, independent edits; no new test cases needed; no C++ changes.

---

## Sprint 5 — Consolidated Status Docs {#sprint-5}

> **Scope:** Replace the current per-file status docs with a single cross-device test matrix that stays readable at 16 devices. Consumes the compacted JSON from Sprint 4.

**Identified in:** Release 5 retrospective: `test-results.md` at 524 lines; `deploy-summary.md` does not scale.

### Planned scope

- `docs/status/index.md`: single table with one row per device, columns for unit tests, live tests, mem free, fps. Generated by `all.py` post-run.
- `docs/status/test-results.md`: unchanged — shows all tests so the end user can see exactly what is covered. (Collapsing to failures only was tried and reverted.)
- `deploy-summary.md`: compress to a header block (date, commit, target count) plus the per-device table already in `docs/status/index.md`. Remove duplicated test lists.
- `docs/status/live-results.md`: upgraded to multi-device matrix (rows = tests, columns = devices). `summarise.py` generates it from `live-results-all.json`.
- Generation: `deploy/summarise.py` (already reads `live-results-all.json` after Sprint 4) writes all three status docs in one pass; no new script needed.
- Definition of done: a 16-device run produces a `docs/status/index.md` under 80 lines.

### Result

| Metric | Before | After |
|--------|--------|-------|
| `test-results.md` lines | 528 | 528 (unchanged — full test list preserved for discoverability) |
| `deploy-summary.md` lines | 132 | 10 |
| `docs/status/index.md` | (new) | 12 lines for 3 devices |
| `docs/status/live-results.md` | PC only, 45 lines | All devices, matrix view |
| `summarise.py` output files | 1 | 3 |

`heap_free_kb` and `fps` added to `device_info` in `live_suite.py` (from `/api/system` and last measured scenario step respectively); stored in `live-results-all.json` for future runs. Heap/fps columns show "—" until next live test run populates them.

9 module doc files updated: `deploy-summary.md#live-system-tests` → `live-results.md` (the Live System Tests section was removed from deploy-summary.md). All other `test-results.md#*` anchors are preserved — `test-results.md` keeps its per-file sections so deep-links from module docs remain valid.

### Definition of done

- `docs/status/index.md` exists and is under 80 lines at 3 devices (12 lines)
- `test-results.md` unchanged: all tests visible per-file with working section anchors
- `deploy-summary.md` contains only the pipeline table + links (10 lines vs 132)
- `live-results.md` shows all devices in a single matrix table
- mkdocs builds without broken-anchor warnings
- 361/361 unit tests pass

### Retrospective

**What went well:** `summarise.py` was already in the right shape after Sprint 4 (reads `live-results-all.json`). Adding two more output files (`index.md`, `live-results.md`) was a clean extension: one function per output, all driven from the same parsed data. The multi-device matrix in `live-results.md` is readable at 3 devices and will scale to 16 without layout changes. Adding the Description column to the matrix took one line.

**What was tricky:** `test-results.md` was initially collapsed to failures-only (528 → 38 lines). This was reverted after review: the full per-file test list is the primary way users and contributors discover what is tested. Collapsing it trades visibility for compactness in the wrong direction. The module doc anchor links (`test-results.md#network-and-wifi` etc.) were also stripped in the process and had to be restored — a good reminder that generated docs have downstream dependents.

The heap/fps columns in `index.md` require one full live test run to populate. Until then they show "—". This is the correct behavior: the columns are ready, the data will appear automatically on the next run.

**Also fixed in this session:** Two ESP32 CI regressions from Sprint 3's `lib_ldf_mode = chain+` change. (1) `AsyncTCP` 3.4.10 and the framework's `WiFi` library both need `NetworkInterface.h` / `Network.h` from the framework's `Network` library. These were not resolved by `chain+` + `strict` because `strict` mode rejects libraries without an explicit platform declaration in their metadata. Fixed by switching to `lib_compat_mode = soft` and adding `lib_ignore = RPAsyncTCP, ESPAsyncTCP` — explicit name-based exclusion of the Pi TCP backend is more robust than relying on platform metadata. (2) `esp32_footprint.py` called `sys.exit(1)` when the build log had no size lines (the build had failed), violating its own "exits 0 always" contract. Fixed by returning `None` from `parse_log` and skipping the report gracefully.

**Seeds for Sprint 6:** The `index.md` format (one row per device) is designed to scale to 16 rows without wrapping. The `live-results.md` matrix format also scales cleanly. Sprint 6 can wire `summarise.py` into `all.py` so the status docs are always regenerated after each full run.

**Complexity estimate:** Low-medium (2/5). The summarise.py refactor was clean; the test-results.md revert added a round-trip of work; the CI fixes required understanding PlatformIO's LDF compatibility modes.

---

## Sprint 6 — USB Hub Scaling {#sprint-6}

> **Scope:** Parallel flash and test across N devices, `group` filter for targeting a subset of the farm, and status docs that split by device type. MCP server deferred to Sprint 7 (not a blocker; the scripts it wraps are now stable).

**Identified in:** Backlog items "Multi-board CI test rig" and "Board farm port management."

### Planned scope

- `devicelist.json`: add `"group"` field (string). `flash.py -group prod` flashes only devices in that group.
- Fix `select()` in `_lib.py`: `default_test_true` and `filters` must be ANDed independently. The previous implementation applied only one condition when filters were present.
- Parallel flash: `flash.py` gets `--workers N` (default 4); `_flash_one(d, esptool) -> bool` extracted; `ThreadPoolExecutor` replaces the sequential loop.
- Parallel live tests: `livetest.py` gets `--workers N` (default 4); `_run_esp32_test(d) -> bool` refactored; `ThreadPoolExecutor` for both ESP32 code paths (with-PC and without-PC).
- `all_devices.py`: `--group <name>` and `--workers N` args; both passed through to `flash.py` and `livetest.py`.
- `all_pc.py`: add `summarise.py` as step 4 (was missing; devices-only pipeline already had it).
- `summarise.py`: `_write_live_results_md()` groups by device type — PC section first, then ESP32 section with chip_model sub-labels (`_short_chip()` strips revision suffix). `_merge_results()` now stores `"type"` and `"env"` in each entry so `summarise.py` can group without re-reading `devicelist.json`.
- `--merge-ports` command and MCP server deferred to Sprint 7.

### Result

| Metric | Value |
|--------|-------|
| Tests | 361/361 passing (unchanged) |
| `flash.py` | `--workers N` (default 4); `_flash_one() -> bool`; `ThreadPoolExecutor` |
| `livetest.py` | `--workers N` (default 4); `_run_esp32_test() -> bool`; `ThreadPoolExecutor` (both paths) |
| `all_devices.py` | `--group <name>` + `--workers N`; both forwarded to flash.py and livetest.py |
| `all_pc.py` | Step 4 (summarise.py) added |
| `summarise.py` | `live-results.md` split by device type; `_short_chip()` strips Rev suffix |
| `_merge_results()` | `"type"` and `"env"` fields added to each entry |
| `select()` fix | `default_test_true` and `filters` now independently ANDed |
| `devicelist.json` | `"group": "default"` added to 3 test:true devices |

### DoD

- [x] `"group"` field added to all test:true device entries in `devicelist.json`
- [x] `select()` fixed: `default_test_true` and `filters` both applied independently
- [x] `flash.py`: `--workers N`; `_flash_one(d, esptool) -> bool`; sequential loop replaced by `ThreadPoolExecutor`
- [x] `flash.py`: `-group <name>` filter supported; `default_test_true` logic ignores `type`/`group` keys
- [x] `livetest.py`: `--workers N`; `_run_esp32_test(d) -> bool`; `ThreadPoolExecutor` for both ESP32 code paths
- [x] `livetest.py` docstring updated with `--workers` and `-group` options
- [x] `_merge_results()`: `"type"` and `"env"` stored in each device entry
- [x] `all_devices.py`: `--group` + `--workers` args; forwarded to flash.py and livetest.py; `esp32_envs` derived from filtered device set
- [x] `all_pc.py`: `summarise.py` wired as step 4; docstring updated
- [x] `summarise.py`: `_short_chip()` helper; `_write_live_results_md()` renders PC and ESP32 sections separately; fallback path also sets `type`/`env`
- [x] All 361 unit tests pass
- [x] `pre-commit run --all-files` clean
- [x] `mkdocs build --strict` clean

### Retrospective

**What went well:** The `ThreadPoolExecutor` pattern is identical in `flash.py` and `livetest.py` — extract a `_foo_one(d) -> bool` function, submit all devices to the pool, collect results with `as_completed`. Per-device log files eliminate I/O contention without any locking. The `--workers` default of 4 covers the current 2-device farm and leaves headroom for growth.

The `select()` bug (OR instead of AND) was latent since Sprint 3. The fix is a two-condition loop with independent guards; adding a dedicated test would have caught it earlier.

The device-type split in `live-results.md` required only an additional grouping pass over the entries — the table-rendering loop already existed. `_short_chip()` (strip ` Rev N` suffix) keeps chip labels readable without hard-coding model names.

**What was tricky:** `all_devices.py --group` must filter both `esp32_envs` (build targets) and the arguments to `flash.py` and `livetest.py`. Forgetting either half would silently build the wrong envs or flash the wrong devices. Deriving `esp32_envs` from `select(group_filter, default_test_true=True)` keeps the two lists in sync automatically.

`livetest.py`'s `default_test_true` logic was updated to mirror `flash.py`'s: ignore `type` and `group` keys when deciding whether to apply the test:true filter. This avoids the footgun of `-type esp32 -group prod` silently selecting all test:true devices rather than the group subset.

**What was deferred:** `--merge-ports` (re-match MAC to port after USB hub reconnect) and the MCP server move to Sprint 7. Neither blocked the parallelism work — the scripts they wrap are now stable.

**Seeds for Sprint 7:** The MCP server can now call `all_pc.py`, `flash.py --group`, and `livetest.py --workers` as stable tool calls. `--merge-ports` closes the USB reconnect gap that would otherwise require manual `devicelist.json` edits after a hub power cycle.

**Complexity estimate:** Low-medium (2/5). The ThreadPoolExecutor pattern is mechanical; the `select()` fix and `--group` propagation required careful review of the call chain.

---

## Sprint 7 — MCP Server {#sprint-7}

> **Scope:** Wrap the now-stable script set as MCP tools so an AI agent can trigger builds, flash firmware, and read test results without leaving the conversation. `--merge-ports` deferred (independent utility, not a pipeline tool).

**Identified in:** Sprint 6 retrospective; backlog item "MCP server for the deploy pipeline."

### Planned scope

- `pyproject.toml`: add `mcp = ["mcp>=1.0"]` as optional dependency group. Install with `uv sync --extra mcp`; activated automatically by `uv run --extra mcp`.
- `deploy/mcp_server.py`: FastMCP server exposing 7 tools: `run_all_pc`, `run_build`, `run_flash`, `run_livetest`, `run_summarise`, `read_status`, `list_devices`. Each tool spawns `uv run deploy/<script>.py` from the project root and returns combined stdout+stderr. Non-zero exit appends `[exit N]`.
- `.mcp.json`: project-level Claude Code configuration. Starts the server with `uv run --extra mcp deploy/mcp_server.py` (no manual `uv sync` step required).
- `--merge-ports` deferred: independent admin utility, not a pipeline tool for an AI agent.

### Result

| Metric | Value |
|--------|-------|
| Tools | 8: `run_all_pc`, `run_all_devices`, `run_build`, `run_flash`, `run_livetest`, `run_summarise`, `read_status`, `list_devices` |
| `mcp` dependency | Optional group; `uv run --extra mcp` handles install automatically |
| `.mcp.json` | Project-level config; Claude Code picks it up without manual setup |
| `list_devices` smoke test | Returns correct device list from `deploy/devicelist.json` |
| `pre-commit run --all-files` | Passed (clang-format + ruff) |

### DoD

- [x] `mcp = ["mcp>=1.0"]` added as optional dependency in `pyproject.toml`; `uv.lock` updated
- [x] `deploy/mcp_server.py` created with 8 tools; all registered correctly (`FastMCP` tool listing verified)
- [x] Each tool spawns `uv run deploy/<script>.py` from `PROJECT_ROOT`; non-zero exit surfaces in output
- [x] `run_all_devices(flashfs, group, workers)` wraps `all_devices.py` — full hardware pipeline in one call
- [x] `run_build(target)` included so an agent can build one env before flashing
- [x] `.mcp.json` at project root; `uv run --extra mcp deploy/mcp_server.py` as the stdio command
- [x] `list_devices` returns correct JSON from `deploy/devicelist.json`
- [x] `pre-commit run --all-files` clean (ruff passes on `mcp_server.py`)
- [x] `--merge-ports` explicitly deferred

### Retrospective

**What went well:** FastMCP reduces an MCP server to decorated Python functions with docstrings — the tool schema is derived automatically from type hints and the docstring. All 7 tools followed the same pattern: build an argument list, call `_run()`, return the string. The `_run()` helper is 8 lines and handles CWD, capture, and exit-code annotation uniformly.

`uv run --extra mcp` in `.mcp.json` is a clean activation mechanism: it installs the `mcp` extra on first launch and is idempotent thereafter. No manual `uv sync` step required for the user.

**What was tricky:** `mcp._tool_manager.list_tools()` is a private API used only for the smoke test. If the FastMCP internal API changes, the test breaks — but the server itself would still work. The public API (starting the server and calling tools via stdio) is what matters for production use.

**What was deferred:** `--merge-ports` remains a backlog item. It is a device-management utility (run once after a USB hub reconnect), not a pipeline step an AI agent would call as part of build/flash/test. Keeping it out of the MCP server keeps the tool list focused on pipeline actions.

**Seeds for Release 7:** The MCP server now gives Claude Code direct access to the deploy pipeline. The next value-add is streaming output (currently each tool collects and returns at the end — a long flash might block for 2 min with no progress). The MCP SDK supports `ctx.report_progress()` for incremental updates.

**Complexity estimate:** Low (1/5). FastMCP makes the implementation trivial; the work was entirely in deciding scope.

---

## Sprint 8 — Memory Guard {#sprint-8}

> **Scope:** Prevent a large module allocation from silently exhausting the heap and leaving the HTTP server unable to serve requests. Add a proactive budget check to the PAL layer; fix `DriverLayer::allocate_()` to use the allocate-before-free pattern already in `EffectsLayer`; wire the guard into both layers so a refused allocation leaves the module disabled and logged rather than broken. Surface the setup result in the UI as a per-module status dot.

**Identified in:** observed on esp32dev (MM-C1BC): `XmasTreeLayout` resolved to a 31x16x31 bounding box (15376 voxels), the `EffectsLayer` OOM left it half-initialised, and the remaining 64KB heap was too small for stable HTTP operation. Root issue is general: any module can request more memory than the device can safely spare.

### Planned scope

- `pal/Pal.h`: add `pal::check_alloc(size_t bytes, size_t reserve_bytes) -> bool`. Returns `false` if `free_heap_bytes() - bytes < reserve_bytes`. Reserve default: 60 KB on ESP32 (covers WiFi buffers + WebServer connection allocation); 0 on PC (no constraint). No allocation is performed.
- `EffectsLayer::allocate_()`: call `pal::check_alloc(npix * sizeof(RGB) * 2, ...)` before `psram_malloc`. On refusal, log a warning and keep the previous buffer (same path as the existing OOM handler).
- `DriverLayer::allocate_()`: fix to allocate-before-free (currently frees first, then allocates, no null check — a refused or failed alloc leaves `physical_.pixels` null). Refactor to match `EffectsLayer` pattern: allocate new, check null, free old only on success.
- `ArtNetOutModule::setup()`: add null check after `malloc(ARTNET_MAX_PKT)`; log and return on failure.
- `StatefulModule`: add `bool setupOk_` flag (default `true`); set to `false` by `runSetup()` if the module's `setup()` call results in a guard refusal or OOM (modules signal this by calling a new `disableSelf()` helper rather than returning void). Expose as `"setup_ok": bool` in `GET /api/modules`.
- Frontend (`app.js`): render a small green or red dot next to each module name in the module list. Reads `setup_ok` from the module JSON returned by `GET /api/modules`. The dot has a tooltip showing the `health` string (already in the module JSON from `healthReport()`) so operators can see live runtime state (fps, heap, etc.) on hover without opening a separate panel. This is the first place `healthReport()` output is visible in the UI.
- Unit test: verify that `EffectsLayer` keeps its previous buffer when `check_alloc` returns false (inject a low-heap PAL stub); verify `setup_ok` is false after a refused alloc.

### Result

| Metric | Value |
|--------|-------|
| Tests | 364/364 passing (361 prior + 3 new) |
| New tests | `EffectsLayer - disableSelf marks setup failed and skips loop`, `EffectsLayer - setupOk resets to true on re-setup after disableSelf`, `DriverLayer - disableSelf marks setup failed` |
| `pal::check_alloc()` | Added to `pal/Pal.h`; `PAL_HEAP_RESERVE_BYTES = 90 KB` (calibrated from live device failure; see below); always returns `true` on PC |
| `StatefulModule` | `setupOk_` field + `disableSelf()` + `setupOk()` accessor; `runSetup()` resets to `true`; `runLoop()` skips `loop()` when `!setupOk_` |
| `EffectsLayer` | Guard + allocate-before-free; `disableSelf()` only when no fallback buffer exists; with a fallback, keeps previous size silently; `runLoop()` guards `loop()` and `publish()` on `setupOk_` |
| `DriverLayer` | Refactored to allocate-before-free; guard + null check; `disableSelf()` on failure; `setupOk_ = true` on success; `onChildrenReady()` runs a proactive `check_alloc` on the new geometry before notifying sources |
| `DriverLayer::onChildrenReady()` | If new geometry would exhaust heap: marks the most recently added layout child `disableSelf()`, returns without resizing — the layout that caused the problem shows red, not EffectsLayer |
| `ArtNetOutModule` | `disableSelf()` + early return on null `pkt_` |
| `GET /api/modules` | `"health"` and `"setup_ok"` fields added to every module entry |
| Frontend | Green/red dot (`&#9679;`) next to each module name; tooltip shows `healthReport()` string; first place live runtime health is visible in the UI |
| Unified MemBoot/MemLive format | `[MemBoot]`/`[MemLive]` lines use `DeltaKB = FreeKB (frag=X%, largest=YKB)[ PR: DeltaKB = FreeKB]` across `Pal.h`, `StatefulModule.h`, and all 4 `Scheduler.cpp` emit sites |
| Uptime display | `SystemStatus` `uptime_s` uiType changed `"display"` to `"time"`; `fmtTime()` helper added to `app.js`; module card and status bar both show `Nd Nh Nm Ns` format |

**Reserve calibration:** initial reserve of 60 KB proved insufficient on MM-C1BC (non-PSRAM esp32dev). Serial log showed `EffectsLayer` allocated 92.2 KB for 31x16x31, leaving only 53.7 KB after `server.begin` (which costs ~28 KB). WiFi could not connect. Raising to 90 KB means `EffectsLayer` refuses the 92.2 KB allocation at setup time (92.2 + 90 = 182 KB > ~177 KB available) and the device retains ~145 KB free after `server.begin` — enough for stable WiFi and HTTP.

### DoD

- [x] `pal::check_alloc(bytes, reserve_bytes)` added to `pal/Pal.h`; `PAL_HEAP_RESERVE_BYTES = 90 KB` (covers server.begin ~28 KB + WiFi buffers ~24 KB + headroom)
- [x] `EffectsLayer::allocate_()`: guard before `psram_malloc`; refused/OOM with fallback buffer keeps previous size without `disableSelf()`; `disableSelf()` only when no fallback exists
- [x] `DriverLayer::allocate_()`: allocate-before-free; null check; refused/failed alloc keeps previous buffer
- [x] `DriverLayer::onChildrenReady()`: proactive `check_alloc(W*H*D * sizeof(RGB) * 2)` before resize; on failure, marks last layout child `disableSelf()` and returns — correct module shows red
- [x] `ArtNetOutModule::setup()`: null check after `malloc`; calls `disableSelf()` on failure
- [x] `StatefulModule::setupOk_` + `disableSelf()` added; `"setup_ok"` and `"health"` fields present in `GET /api/modules` response
- [x] Frontend: green/red dot per module card driven by `setup_ok`; tooltip shows `health` string from `healthReport()`
- [x] 3 unit tests cover `disableSelf()`, `setupOk()`, `runLoop()` skip, and hot-reload reset
- [x] 364/364 unit tests pass
- [x] PC build clean; esp32dev and esp32s3 builds clean (incl. NetworkInterface linker fix via `BuildSources`)
- [x] Unified MemBoot/MemLive log format: `DeltaKB = FreeKB (frag=X%, largest=YKB)` with optional PSRAM suffix across all emit sites
- [x] `uptime_s` control uses `"time"` uiType; `app.js` `fmtTime()` formats as `Nd Nh Nm Ns` in module card and status bar

### Retrospective

**What went well:** The `disableSelf()` + `setupOk_` pattern is clean and minimal: one bool, one method, two touch points in `runSetup()` and `runLoop()`. Every allocating module (`EffectsLayer`, `DriverLayer`, `ArtNetOutModule`) needed only a small, localised change. The `EffectsLayer` already had the allocate-before-free pattern and OOM keep-previous logic; adding the guard was two lines.

`check_alloc` using `free_heap_bytes() == 0` as the PC sentinel is self-documenting and avoids a platform ifdef. On PSRAM devices the internal heap stays large, so the guard passes without special-casing PSRAM.

The frontend dot + tooltip is the first place `healthReport()` output is visible in the UI, which gives it real value beyond automated tests.

Unifying the MemBoot/MemLive log format (`DeltaKB = FreeKB (frag=X%, largest=YKB)`) across all four emit sites in `Scheduler.cpp`, `StatefulModule.h`, and `Pal.h` made the serial capture easy to read in one pass. Adding a dedicated `"time"` uiType for `uptime_s` cleaned up both the module card (was showing raw `98`) and the status bar in a single `fmtTime()` helper.

**What was tricky:** Three non-obvious issues emerged only from live device testing.

First, the 60 KB reserve was too low. `server.begin` costs ~28 KB — a cost that is invisible at the time `EffectsLayer` runs its guard during setup, but materialises later. The MM-C1BC serial log made this clear: 53.7 KB free after boot, WiFi unable to connect. The reserve needs to budget for everything that happens after the last module setup, not just WiFi steady-state. 90 KB covers this.

Second, red dot attribution was wrong. Initially `EffectsLayer` called `disableSelf()` on itself when a resize was refused but it still had a working buffer. From the user's perspective, EffectsLayer was still running fine at the old size — the module that caused the problem was the layout that forced the geometry increase. Fixing this required a two-part change: `EffectsLayer` stays green when it has a fallback; `DriverLayer::onChildrenReady()` runs the same proactive check and marks the most recently added layout child red before the resize is even attempted. The result matches operator intuition: add an oversized XmasTreeLayout, it turns red; the pipeline keeps running at the previous geometry.

Third, `EffectsLayer` overrides `runLoop()` (to add `publish()`), so the base class `runLoop()` guard alone was not sufficient — the override also needed `setupOk_` guards on both `loop()` and `publish()`.

**Seeds for next sprint:** The `disableSelf()` mechanism is available to any module. The `setup_ok` field in the API is a foundation for a future aggregate health view across devices. The 8 KB log ring buffer (Sprint 2) is a meaningful static cost on non-PSRAM esp32dev devices — see Release Backlog.

**Complexity estimate:** Low-medium (2/5). Small targeted changes across 6 files; reserve calibration and red dot attribution required live device debugging that was not anticipated at scope time.

**Live device memory analysis (post-sprint, from MemBoot/MemLive data):**

After adding unified MemBoot/MemLive logging (format: `DeltaKB = FreeKB (frag=X%, largest=YKB)`), the esp32dev (MM-C1BC, no PSRAM) baseline is:

| Stage | Free | Largest | Frag |
|-------|------|---------|------|
| RAM at start | 256 KB | - | - |
| After DriverLayer+EffectsLayer setup | ~235 KB | 108 KB | 55% |
| After Network setup | ~183 KB | 108 KB | 41% |
| After server.begin | ~149 KB | 80 KB | 47% |
| Live steady-state (WiFi churn) | 109-126 KB | 60-72 KB | 41-48% |

The device is operational at the current configuration, but margin is thin: the live free-heap floor of ~109 KB sits only ~19 KB above the 90 KB reserve. This is enough to run but no room for additional module allocations.

**Is 90 KB too high for the reserve?**

No — the 90 KB is not idle free space, it is forward-budgeted for costs that materialise after module setup runs its guard:

| Cost | Observed |
|------|----------|
| `server.begin` | 28-30 KB (both devices) |
| WiFi packet buffers (steady state) | 23-40 KB churn per second |
| HTTP/WS connection headroom | ~10 KB per concurrent request |
| Fragmentation dead space (40-50% frag) | ~20-30 KB unusable for contiguous alloc |

Lowering to 50 KB would be unsafe: with 177 KB free at `EffectsLayer` guard time, a 127 KB allocation would pass (177-127 = 50 KB), but `server.begin` alone costs 28 KB, leaving only ~22 KB — not enough for WiFi.

**Total free vs largest block: which is the better guard?**

The current guard uses `free_heap_bytes() >= bytes + reserve`, i.e., total free. A stronger alternative is a dual guard:

1. `free_heap_bytes() >= bytes + PAL_HEAP_RESERVE_BYTES` — ensures global headroom for WiFi + server
2. `max_alloc_bytes() >= bytes` — ensures the allocation is physically possible given current fragmentation

The second check is currently implicit (a fragmented heap would return null from malloc), but making it explicit would surface the problem earlier with a clearer error message. On esp32dev the frag is already 55% after DriverLayer setup, so largest block (108 KB) is already a binding constraint for large allocations — not just total free.

**Options to reduce memory pressure on classic ESP32 (pick up in R7/R8):**

1. **Reduce log ring buffer size** (currently 8 KB .bss; `LOG_RING_SIZE` is a compile-time constant). Halving to 4 KB on non-PSRAM devices saves 4 KB of static RAM. Reducing to 2 KB saves 6 KB. The ring holds 64 x 128-byte entries; 32 x 128 B = 4 KB holds the most recent 32 log lines, sufficient for `GET /api/log` and crash context.

2. **Tune WiFi driver buffer counts** via `build_flags` in `platformio.ini`. Arduino esp32 exposes some lwIP/WiFi `sdkconfig` options at compile time. Reducing `CONFIG_ESP32_WIFI_DYNAMIC_RX_BUFFER_NUM` from 32 to 8-16 can reclaim 8-12 KB of heap at the cost of increased packet-drop risk under heavy UDP load (ArtNet/DDP). This is the single largest tunable lever.

3. **Dual `check_alloc` guard** (total free + largest block): change `pal::check_alloc` to also check `max_alloc_bytes() >= bytes`. This avoids allocations that would succeed in bytes-available terms but leave the heap too fragmented for `server.begin`.

4. **Lower `PAL_HEAP_RESERVE_BYTES`** conditionally: if WiFi buffer tuning reduces steady-state churn from ~40 KB to ~20 KB, the reserve could be reduced from 90 KB to 70 KB, freeing 20 KB of guard budget for module allocations.

5. **PSRAM-backed log ring on S3** (`#ifdef ARDUINO && heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0`): move the 8 KB ring to PSRAM at setup, freeing 8 KB of internal RAM. No impact on esp32dev.

**ESP-IDF WiFi vs Arduino WiFi:**

The Arduino WiFi stack is a thin wrapper over the same ESP-IDF lwIP + WiFi driver. The underlying memory footprint is identical — the difference is tuning access. With bare ESP-IDF (no Arduino), `menuconfig` exposes all buffer counts and stack sizes directly. With Arduino, only a subset are reachable via `build_flags` / `board_build.cmake_extra_args`. Migrating from Arduino to bare ESP-IDF (deferred to R7/R8 if needed) would give full control but requires porting away from `LittleFS.h`, `WiFi.h`, `Serial`, and the Arduino main task. The WiFi fragmentation pattern seen on esp32dev (±5-15 KB per second) is normal lwIP buffer cycling and is not reduced by switching frameworks — only by reducing buffer counts or switching from dynamic to static buffers (`CONFIG_ESP32_WIFI_STATIC_RX_BUFFER_NUM`).

---

## Release 6 Backlog

Items identified in this release theme that do not fit the sprints above:

- **Copier template for multi-device products.** If projectMM is used as a base for multiple independent device products, Copier enables scaffolding and upstream-sync. Deferred: no multi-product use case yet.
- **HIL instrument integration.** A `pytest -m hil` tier reading from a logic analyzer or power profiler closes the electrical validation gap. Hardware (DLA Mini, 24 MHz logic analyzer) and the manual capture workflow are documented in [testing.md, "Electrical validation with a logic analyzer"](../developer-guide/testing.md#electrical-validation-with-a-logic-analyzer). Deferred: needs scripted capture + decode + assertion harness.
- **Architecture Decision Records.** A `docs/adr/` directory with numbered ADRs (ADR-0001, ...) makes individual design decisions easier to cite and search. Deferred: rationale currently lives in `architecture.md` and sprint retrospectives.
- **`GET /api/log` streaming.** Sprint 2 adds a ring buffer; a follow-on could stream it over WebSocket to the frontend log pane.
- **`HEALTH module=` serial suppression.** Sprint 2 change-gates and time-limits health serial output (60 s window). Moving `LOG_HEALTH` in `printHealthReports()` to `LOG_DEBUG` would further suppress it in normal runs while keeping it available via `--log-level debug`. Deferred: `GET /api/system` and `GET /api/log` already expose the same data.
- **Static RAM cost of log ring buffer and Scheduler fields on non-PSRAM devices.** Sprint 2's 8 KB log ring buffer (`LOG_RING_SIZE = 8192`) and the ~104 B added to `Scheduler` (4 new fields for TIMING gate logic) are permanent static RAM costs. On esp32dev (no PSRAM, ~320 KB total RAM), every KB of `.bss`/`.data` competes directly with heap. The ring is the larger concern: it cannot be moved to PSRAM without a PAL extension. Pick up in R7/R8 when device-class memory budgets are reviewed: options include making the ring size a compile-time constant per device class, moving to PSRAM-backed allocation in `setup()`, or reducing the default ring size on classic ESP32.
