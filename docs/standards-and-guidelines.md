# projectMM — Standards and Guidelines

> This document defines how we write code, review contributions, and use AI tooling in projectMM. Architecture lives in [architecture.md](architecture.md); design rationale in [design.md](design.md); build and toolchain in [implementation.md](implementation.md).

---

## Coding Standards

### C/C++ (backend)

- **Target:** C++17 where available on all platforms; avoid features that break ESP-IDF's toolchain.
- **Naming:** `CamelCase` for classes, `camelCase` for methods and variables, `UPPER_SNAKE` for constants and macros.
- **Headers:** one public class per header where reasonable. Keep headers free of heavy includes — forward declare when possible.
- **Memory:** no raw `new`/`delete` in Module code. Acquire in `setup()`, release in `teardown()`. A Module that leaks on teardown is a bug.
- **Hot path discipline:** no allocations, no blocking calls, no logging at info level or above in `loop()` on the hot path. Measure, don't guess. Blocking I/O (e.g. `printf` to a saturated UART TX buffer) inflates the measured loop time of the module that triggered it — if a module's timing looks unexpectedly high, check whether it is logging faster than the output channel can drain.
- **Platform-specific code:** goes behind the platform abstraction layer. Modules do not `#ifdef ESP32` — if they need to, the abstraction is missing something.
- **Comments:** document classes, non-trivial functions, and any variable whose purpose is not obvious from its name. Comments explain *why*, not *what*.

### JavaScript (frontend)

- **No framework** for now (see [design.md](design.md#frontend-approach)). Plain HTML/CSS/JS.
- **No build step** unless a Module genuinely requires one. The frontend should be serveable directly from the runtime on an ESP32.
- **Module boundaries:** one file per logical unit. Global state is explicit, not implicit.
- **Naming:** matches the backend convention where they meet (e.g. state keys, JSON schema fields).

### JSON schemas

- **Schema-first.** Every Module's JSON UI description is part of its definition of done, not an afterthought.
- **Stable keys.** Renaming a control is a breaking change and requires a migration note.

---

## Human and AI Readability

**Human readability comes first.** Classes, variables, and functions are documented inline. A reader should be able to understand a file without jumping across the repository.

**AI readability follows from that.** We do not write separate AI-targeted comments or mirror documentation. If an AI agent cannot contribute, a human probably cannot either — the fix is better human-readable code, not AI-specific scaffolding.

**Reading the code is not the documentation.** If a contributor needs to read source to understand *what a Module does*, the Module is missing its doc page. If they need to read source to understand *why the architecture is shaped this way*, a design document is missing.

---

## Anti-Debt Checklist

Every PR is reviewed against these rules. They are also the design principles in [design.md](design.md#anti-debt-as-a-design-constraint), repeated here in checklist form:

- [ ] No implicit conventions — anything a contributor needs to know is in a document or in a comment on the thing itself.
- [ ] No dead code paths — features that "might be useful later" are not added until needed.
- [ ] No new dependency without a measured footprint and an exit strategy.
- [ ] No monolithic internals — each component is replaceable in isolation.
- [ ] Hot path is clean — no allocations, no blocking, no surprise work.
- [ ] Teardown is complete — running `setup` → `loop` → `teardown` leaves no residue.
- [ ] Tests cover the Module's actual behavior, not just compilation. See [Testing](#testing).

---

## Testing

The goal is **non-trivial tests.** A test that only verifies "the code compiles and returns 0" has negative value — it creates the illusion of coverage without catching regressions. Every Module should have tests that exercise its real behavior: state transitions, output correctness, boundary conditions.

**Platform abstraction and testability.** The platform abstraction layer is also a testing seam. Code that calls the abstraction can be tested on PC with a test implementation of the abstraction, independent of ESP32/rPi hardware. When a call is hard to test only because it touches a platform, that is a signal the abstraction is in the wrong place — move the call behind the abstraction and test against a fake.

See [implementation.md](implementation.md#testing) for test levels (unit, integration, platform, hardware-in-the-loop) and tooling. The unit/integration framework is [doctest](https://github.com/doctest/doctest) — single-header C++, runs on PC, rPi, and ESP32, already proven in MoonLight.

---

## Definition of Done for a Module

A Module is not merged until all of these are in place:

- [ ] **Tests** — non-trivial doctest cases covering the Module's real behavior (state transitions, output, boundary conditions). A compile-only test does not count.
- [ ] **Doc page** — a short page under `docs/` describing what the Module does, its controls, and any platform constraints. Partly auto-generated from the JSON UI description where possible.
- [ ] **JSON schema** — control definitions and state fields, versioned.
- [ ] **Footprint** — the Module's contribution to flash and heap is reported by CI and does not push the ESP32 classic build over budget.

This list is deliberately short for iteration 5 and will grow as we learn what is actually missing in practice.

---

## Footprint Budgeting

The ESP32 classic flash/heap budget is enforced by an **automated CI report** on every PR (implemented in [Release 1, Sprint 10](development/release-01.md#sprint-10-websocket-pixel-preview-and-footprint-ci)). The report is written to the GitHub Actions step summary and shows the delta versus the last `main` build so a regression is visible before it is merged.

### Budget caps (ESP32-D0WDQ5-V3, 1.25 MiB flash / 320 KiB static RAM)

| Metric | Total | Budget cap | Yellow (near limit) | Red (over budget) |
|---|---|---|---|---|
| Flash | 1 310 720 B | 1 048 576 B (1 MiB, 80%) | > 943 718 B (90% of cap) | > 1 048 576 B |
| Static RAM | 327 680 B | 65 536 B (64 KiB, 20%) | > 58 982 B (90% of cap) | > 65 536 B |

Thresholds are constants in `scripts/esp32_footprint.py` (`FLASH_BUDGET_BYTES`, `RAM_BUDGET_BYTES`, `YELLOW_THRESHOLD`). Update there first, then update this table.

**How CI computes the delta:** the `build-esp32` job caches a baseline JSON (flash/RAM bytes) after every successful build. On the next run — whether a push to `main` or a PR — it restores the most recent cached baseline, parses the new build log, and writes a comparison table to the step summary.

Rule of thumb: if a change to one Module makes another Module too large to fit, the change is the problem, not the victim.

---

## AI in the Workflow

projectMM uses AI agents as first-class contributors. We stay tool-agnostic: currently **Claude Code** for generation and **CodeRabbit** for PR review, with active experiments on others.

**Rules:**

- AI-generated code is held to the same review bar as human code. No "AI wrote it" exemptions.
- AI-generated commits are labeled as such (commit trailer or PR description).
- An AI agent must be able to run the test suite locally or in CI before the PR is considered ready.
- We borrow [MoonLight's AI guidelines](https://moonmodules.org/MoonLight/develop/standardsguidelines/#artificial-intelligence) as a starting point and evolve them here.

---

## Contribution Workflow

1. **Pick or open an issue.** No work lands without a tracked rationale.
2. **Branch from `main`.** Short, descriptive branch names.
3. **Write the change with tests.** Tests first when practical.
4. **Open a PR.** Fill in the template: what changed, why, how tested, footprint impact on ESP32 classic.
5. **Automated review.** CI builds all platforms; CodeRabbit (or equivalent) comments.
6. **Human review.** At least one maintainer approval required.
7. **Merge.** Squash-merge by default; keep `main` linear.

**Lowering the barrier to a first contribution is an explicit goal.** A new contributor — human or AI — should be able to make a meaningful change on day one. If the workflow blocks that, the workflow is wrong.
