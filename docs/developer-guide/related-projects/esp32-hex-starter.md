# Related Project: esp32-hex-starter

> Source: [github.com/theelims/esp32-hex-starter](https://github.com/theelims/esp32-hex-starter)

esp32-hex-starter is a Copier template for ESP32-S3 firmware projects optimized for AI-assisted (agentic) development. Its author describes it as an **agentic harness**: a set of tools, patterns, and hard validators that allow an AI agent (or a reviewer agent) to see what the code does and improve on it, while giving the agent clear guardrails it cannot circumvent.

From the author directly:

> "It is a firmware architecture pattern. Basically the same you came up with. Separate core logic from the chip with a HAL. Then the core logic becomes testable. It's almost at a level I can give it a test fly. Agentic blinky. Toggle an IO pin and read it with an oscilloscope or logic analyzer while inspecting with JTAG/GDB and fully unit tested. The whole thing is what is called an agentic harness: it enables the agent, or a validator/reviewer agent to see what the code does, so it can improve on it. It gives clear and enforceable guardrails the agent cannot circumvent."

This is a genuine peer project: independently arrived at the same core insight, then pushed further into tooling, scaffolding, and agentic workflow automation.

---

## Side-by-Side Comparison

| Concept | esp32-hex-starter | projectMM |
|---|---|---|
| **Core architecture** | Hexagonal-lite (ports + adapters) | Module runtime (StatefulModule + PAL) |
| **Hardware abstraction** | HAL: `adapters_esp32/` (real) vs `adapters_fake/` (test doubles) | PAL: compile-time `#ifdef` switch (`pal::millis()`, `pal::udp_bind()`, etc.) |
| **Platform targets** | ESP32-S3 + ESP32-C6 (hardware), host PC (GoogleTest) | ESP32, Raspberry Pi, PC (peer builds from sprint 1) |
| **Build framework** | PlatformIO + ESP-IDF (rejected Arduino for weaker abstractions) | PlatformIO (Arduino framework) + CMake (PC/Linux) |
| **Python tooling** | uv workspace, `uv.lock`, `mypy --strict` | pip / plain scripts; no workspace manager |
| **Project scaffolding** | Copier template: interactive prompts generate a new project | No scaffolding; clone the repo and start adding modules |
| **Board / pin definition** | `hardware/board.yaml` auto-generates `Pins.hpp`; raw GPIO literals banned | No formal pin map; pins live inside module headers; board presets planned (backlog) |
| **Config format** | YAML for board facts; no YAML elsewhere | JSON throughout (REST API, state files, UI schema, scenario files) |
| **Testing framework** | GoogleTest (native) + Unity (on-target) | doctest (single-header, same binary compiles natively and on-target) |
| **Testing tiers** | 4-tier pyramid (native GoogleTest, Python simulation, on-target Unity, HIL) | 4-level classification (smoke, format, behavioral, integration) + live suite on real hardware |
| **HIL (Hardware-in-Loop)** | Optional `tools/hil/` bench with oscilloscope, power profiler, logic analyzer | Live suite via REST/WebSocket against live device; no bench instruments yet |
| **Simulation tier** | `tools/sim/`: Python device simulation with recorded sensor traces | In-process scenario replay (JSON scenario files driven via REST) |
| **MCP integration** | `esp-idf-mcp` (Kconfig/build) + `serial-mcp-server` (serial I/O to board) | No MCP integration |
| **Agentic guardrails** | Pre-commit hooks enforce pin constants, ISR attributes, no runtime allocation, `mypy --strict` | CI enforces clang-format, cppcheck, ruff; no pre-commit hooks yet |
| **Dynamic allocation** | Banned after `app_main()` returns (hook-enforced) | Banned inside `loop()` (convention, not enforced) |
| **Module lifecycle** | Constructor injection; adapters injected at composition root (`main.cpp`) | `setup()` / `loop()` / `teardown()`; config injected via `setProps()` / `setInput()` |
| **Hot-reload** | Not addressed (board-definition is static) | First-class: modules added, removed, rewired at runtime via REST |
| **UI / frontend** | No frontend; firmware only | Generic JSON schema interpreter (no framework, no per-module HTML) |
| **State persistence** | NVS / flash (ESP-IDF native) | LittleFS JSON files (`state/<id>.json`); gitignored |
| **ADRs** | Explicit Architecture Decision Records in `docs/adr/` | Rationale inline in `architecture.md` and sprint retrospectives |
| **Documentation style** | `embedded-coding-rules.md` + ADRs; machine-readable rules with `(H)` markers for hooks | `standards.md` + `CLAUDE.md` guidance for AI agents |

---

## Concept Glossary

The following concepts appear in esp32-hex-starter and are worth understanding before drawing lessons.

### Copier

Copier is a Python project-scaffolding tool. You run `uvx copier copy gh:theelims/esp32-hex-starter my-project` and it asks a series of questions (board variant, partition scheme, which HIL instruments you have) and generates a complete project directory from a Jinja template. Answers are stored in `.copier-answers.yml` so that later `copier update` can replay a rebase-style merge when the template evolves.

**projectMM equivalent:** None. You clone the repo and start adding modules. Copier would be useful if projectMM became a library that multiple device projects derive from.

### Hexagonal Architecture

Hexagonal architecture (also called ports-and-adapters) organizes code into three layers:

- **Core** (`components/core/`): pure business logic, no hardware includes. Defines port interfaces (e.g. `IClock`, `ISensor`).
- **Real adapters** (`components/adapters_esp32/`): implement those interfaces using the actual ESP-IDF SDK.
- **Fake adapters** (`components/adapters_fake/`): implement the same interfaces in memory for use in GoogleTest.

The composition root (`main.cpp`) is the only place that decides which adapter to inject. Core logic never sees an ESP-IDF symbol. This makes ~80% of the firmware testable on a development machine with sub-second compile/run cycles.

**projectMM equivalent:** PAL. The same idea executed differently (see next section).

### HAL vs PAL: the naming question

Both projects separate hardware-specific code from portable logic. The naming differs:

| | esp32-hex-starter | projectMM |
|---|---|---|
| Name | HAL (Hardware Abstraction Layer) | PAL (Platform Abstraction Layer) |
| Mechanism | Separate source directories; adapter chosen at link time via DI | Single header (`Pal.h`) with `#ifdef ARDUINO / IDF_VER / else` branches |
| Scope | Full interface segregation; core never sees a hardware symbol | Thin wrapper functions; module code calls `pal::millis()` etc. |

The word "Platform" was chosen in projectMM because the targets are whole platforms (Arduino framework, ESP-IDF, POSIX), not just hardware chips. "HAL" implies chip-level registers; "PAL" implies operating environment. Either name is defensible. The structural approach in esp32-hex-starter (separate directories, interface injection) is stronger for large projects because the compiler enforces the boundary; PAL's `#ifdef` approach relies on discipline.

**Recommendation:** Keep calling it PAL, but consider adding a compile-time guard: a CI step that compiles `src/core/` in isolation (without any PAL symbols available) would catch modules that accidentally call platform code directly.

### uv

`uv` is a modern Python package and project manager (written in Rust, by Astral, the makers of `ruff`). It replaces `pip` + `venv` + `pip-tools` in a single fast binary. It supports workspaces (one `pyproject.toml` per tool, one shared `.venv/`, one committed `uv.lock`).

esp32-hex-starter uses a uv workspace for all Python tools: simulation, HIL benchmarking, code generation, and pre-commit hooks. `pip` is explicitly banned in `.claude/settings.json` to prevent agent drift.

**projectMM equivalent:** Plain Python 3 scripts in `deploy/` with no virtualenv or lockfile. `pip install` is manual. This is fine for the current scale but will cause reproducibility issues if dependencies accumulate. `uv` with a `pyproject.toml` + `uv.lock` would fix this with one `uv sync` command.

### HIL Bench (Hardware-in-Loop)

HIL testing connects real instruments to a real device under test and runs automated assertions against electrical behavior, not just software behavior. In esp32-hex-starter, HIL is an optional tier (`tools/hil/`) that can include:

- An oscilloscope measuring pulse width or waveform shape
- A power profiler measuring current draw
- A logic analyzer capturing protocol traffic

The template generates the `tools/hil/` directory and `pytest -m hil` configuration if you select instruments during scaffolding. Tests are written in Python using the instrument's API.

**projectMM equivalent:** The live suite (`deploy/livetest.py`) is behavioral HIL: it drives a real ESP32 via REST and asserts on JSON responses, fps, heap free, and pixel checksums. It does not yet attach to bench instruments. The scenario replay (`deploy/scenario.py`) goes one step further by recording and replaying structured workflows. Adding oscilloscope assertions (e.g. verify a PWM pin toggles at the expected frequency) would close the remaining gap.

### Inner-loop iteration time

A recurring theme in both projects: **if the inner loop takes minutes, context windows burn and quality collapses.**

On a typical embedded project, the feedback cycle for a code change is: edit → cross-compile (30-90 s) → flash (15-45 s) → observe behavior (manual or serial). That is 1-3 minutes per iteration. An AI agent running hundreds of iterations will exhaust its context window (and the developer's patience) before converging on a correct solution.

esp32-hex-starter solves this by making ~80% of logic testable natively on the host PC (millisecond compile, millisecond run) and reserving on-target cycles for the hardware-specific 20%. The hexagonal architecture enforces which tier each test belongs to.

projectMM solves it from the runtime direction: the module lifecycle (`setup/loop/teardown`) and the scenario system run on PC natively via CMake, so most behavior can be tested without hardware. The compile step is ~10 s on PC; the test binary runs 357 tests in under 1 s.

Both are correct approaches. The critical insight is the same: give the agent a path to correctness that does not require hardware.

### YAML vs JSON

esp32-hex-starter uses YAML for `hardware/board.yaml` (pin maps) and `copier-answers.yaml` (scaffold configuration). The rest of the project uses standard source files.

projectMM uses JSON throughout: REST API responses, state files (`state/<id>.json`), UI schema, scenario files, and test fixtures. The reasoning:

- JSON is natively parsed on ESP32 (ArduinoJson is the dominant library).
- REST APIs return JSON; the frontend speaks JSON.
- JSON has no ambiguous indentation or multi-line string syntax.
- Scenario files are valid REST payloads; they can be sent directly to the live device.

YAML is more human-readable for configuration files that are edited by hand (board pin maps, copier answers). JSON is more consistent for data that flows through APIs. Both projects made reasonable choices for their respective contexts.

### MCP (Model Context Protocol)

MCP is an open protocol (from Anthropic) that lets AI assistants connect to external tools via a standard JSON-RPC interface. An MCP server exposes "tools" that the agent can call without copying documentation into the prompt.

esp32-hex-starter configures two MCP servers (stored in committed `.mcp.json`):

- **esp-idf-mcp**: lets the agent set Kconfig options and trigger builds ("tweak `CONFIG_SPIRAM_MODE_OCT` and rebuild") without reading the full Kconfig documentation tree.
- **serial-mcp-server**: enumerates serial ports, connects to the dev board, sends commands, and captures responses. This closes the hardware feedback loop entirely inside the agent session.

**projectMM equivalent:** None currently. The closest analogue would be an MCP server wrapping `deploy/livetest.py` so an agent could trigger builds, flash, and read live test results without leaving the conversation. This would be a meaningful addition.

### Scaffold / Copier template

A scaffold is a project template that generates a working skeleton from a set of answered questions. Copier is the scaffolding tool; the template is the repository itself.

esp32-hex-starter generates:
- Directory structure (core, adapters_esp32, adapters_fake, board, tests, tools/sim, tools/hil)
- PlatformIO environments for native, target, and debug
- GitHub Actions CI with a 12-combination matrix (2 HIL configs, 2 MCP settings, 3 board variants)
- Pre-commit hooks, embedded coding rules, ADRs, `uv.lock`, `.mcp.json`

**projectMM equivalent:** None. projectMM is a self-contained product, not a template. If projectMM's module runtime were factored into a library, a Copier template could scaffold new device projects that import it.

### Fixed board definition (YAML) vs UI-defined boards

esp32-hex-starter defines the board in `hardware/board.yaml` at project creation time. All GPIO pin numbers flow from there into generated `Pins.hpp`. Raw pin literals in C++ source are banned by pre-commit hooks. The board is static: it reflects the physical hardware.

projectMM takes the opposite approach: there is no board YAML. Layouts (GridLayout, XmasTreeLayout, RingLayout) are defined at runtime through the UI and stored in `state/modulemanager.json`. The physical pixel topology is part of the running state, not the compiled firmware. Board presets (e.g. a named 16x16 matrix, a specific xmas tree) are on the backlog as a convenience feature.

These are genuinely different use cases:
- esp32-hex-starter: one board, fixed hardware, multiple firmware builds against it.
- projectMM: one firmware, reconfigurable pixel topology at runtime for any physical arrangement.

Both could benefit from the other's approach: projectMM would benefit from a GPIO/hardware pin YAML that prevents hallucinated pin references; esp32-hex-starter would benefit from runtime-reconfigurable layouts for products with user-selectable configurations.

---

## What esp32-hex-starter Can Learn from projectMM

**Runtime module system.** The `setup()` / `loop()` / `teardown()` lifecycle, hot-reload, and runtime wiring via REST are unique to projectMM. Hexagonal-lite has no equivalent: adapters are injected at compile time and cannot be swapped without a rebuild. For products where the user can reconfigure the pipeline (add/remove effects, change layout) without reflashing, projectMM's model is significantly more capable.

**Scenario-based integration testing.** projectMM's JSON scenario files (recorded once, replayed against any device via REST) are a practical alternative to HIL instrument automation. They capture real user workflows and assert on observable outputs (pixel checksums, fps, heap) without requiring physical lab equipment.

**Multi-target peer builds.** projectMM targets ESP32, Raspberry Pi, and PC from the same source tree from day one. esp32-hex-starter targets ESP32-S3 and ESP32-C6 but does not address Linux SBCs. The PAL approach scales across a wider hardware range.

**Live metrics in status pages.** The deploy pipeline generates `docs/status/index.md` and per-platform `docs/status/live-results-{env}.md` files automatically after each run. This gives a persistent, human-readable record of what passed on which device without opening CI logs.

**Generic frontend.** The JSON schema interpreter in the frontend renders any module's controls without per-module HTML. New modules get a UI for free. This is hard to replicate without a runtime, but the idea of schema-driven UI generation is applicable to any project that exposes configuration.

---

## What projectMM Can Learn from esp32-hex-starter

**Pre-commit hooks with hard enforcement.** esp32-hex-starter bans raw GPIO literals, enforces ISR attributes, rejects dynamic allocation, and checks Python with `mypy --strict` — all before a commit lands. projectMM relies on CI (clang-format, cppcheck, ruff) but lets bad patterns reach CI rather than catching them locally. Pre-commit hooks with `pre-commit install` would tighten the loop.

**uv workspace for Python tooling.** `deploy/` has grown to 10+ Python scripts with no dependency lockfile. Adding a `pyproject.toml` and `uv.lock` would make `uv sync` the single setup command for new contributors, and prevent silent breakage when dependencies drift.

**HAL interface segregation (compile-time enforcement).** PAL's `#ifdef` approach works and is simple, but it relies on discipline. A stricter model (compile `src/core/` as a separate target with no platform headers on the include path) would make violations a compile error rather than a code review finding. This is exactly what `adapters_esp32/` vs `adapters_fake/` gives you in hexagonal-lite.

**Copier template for multi-device projects.** If projectMM's module runtime is used as a base for multiple independent device products, a Copier template would let each product project be scaffolded and kept in sync without forking. The `copier update` workflow (diff3 rebase) handles upstream changes cleanly.

**MCP server for the deploy pipeline.** An MCP server wrapping `deploy/build.py`, `deploy/flash.py`, and `deploy/livetest.py` would let an AI agent trigger builds, flash firmware, and read test results without leaving the conversation. This is the direct equivalent of esp32-hex-starter's `serial-mcp-server`.

**HIL instrument integration.** The live suite asserts on REST responses. Adding a `pytest -m hil` tier that reads from a logic analyzer or power profiler would close the electrical validation gap. Useful for verifying Art-Net signal quality, LED driver timing, and power budgets under load. The manual capture workflow using a DLA Mini (24 MHz, `fx2lafw` driver) is documented in [testing.md — Electrical validation with a logic analyzer](../testing.md#electrical-validation-with-a-logic-analyzer).

**Architecture Decision Records.** Rationale in projectMM lives inline in `architecture.md` and sprint retrospectives. A dedicated `docs/adr/` directory with numbered records (ADR-0001, ADR-0002) makes individual decisions easier to cite, search, and link.

**Explicit "agentic harness" framing.** esp32-hex-starter names the pattern: every tool, hook, and convention exists to give the agent a verifiable feedback loop. Framing projectMM's deploy pipeline, scenario system, and live suite explicitly as an agentic harness in `CLAUDE.md` or `architecture.md` would communicate the intent to future contributors.

---

## Summary

Both projects independently arrived at the same insight: separate core logic from hardware so that ~80% of the firmware can be tested on a development machine with sub-second feedback. The author of esp32-hex-starter calls this an "agentic harness" — guardrails the AI cannot circumvent (generated pin constants, pre-commit hooks, typing discipline) combined with fast feedback loops (native tests, MCP tool access, HIL bench).

projectMM diverged where its domain demanded it: a runtime that lets the user reconfigure the pixel pipeline without reflashing, a generic UI, and a multi-target build (PC, Raspberry Pi, ESP32) as a first-class concern.

The sharpest gaps on projectMM's side are tooling-level: no uv lockfile, no pre-commit hooks, no MCP server, and no compiler-enforced PAL boundary. All four are addressed in Release 6: uv, pre-commit hooks, and a compile-time PAL boundary check land in [Sprint 1](../../development/release-06.md#sprint-1); the MCP server wrapping the deploy pipeline lands in [Sprint 6](../../development/release-06.md#sprint-6).
