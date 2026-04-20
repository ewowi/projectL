# Release 1 — Proof of Concept

> **Status:** Complete | **Sprints:** 10 | **GitHub Release tag:** *(pending)*

Release 1 proves the core idea end to end: a cross-platform module runtime with a scheduler hot path, producer/consumer pixel pipeline, JSON-driven UI served from the device, and automated CI on PC and ESP32. No real LED output yet — that is Release 2 territory.

---

## How to Read This Document

Each sprint below follows the same structure:

- **Scope** — what the sprint set out to achieve: goal, concrete deliverables, and definition of done.
- **Result** — what was actually delivered: test counts, timings, footprint measurements, and commit references.
- **Retrospective** — what was learned, what questions were raised, and what decisions were made that feed into subsequent sprints. Decisions are summarized here with links to the documents where they are recorded in full.

Sprints are numbered sequentially within the release. Earlier sprints lay foundations; later sprints build on them. If you are looking for a specific topic, the sprint titles in the table of contents should guide you.

---

## Sprint 1 — Project Vision and Architecture

*Design-only sprint. Four Q&S (Questions and Suggestions) cycles that established the project's vision, architecture, and design — no code produced.*

### Scope

**Goal:** define the project's identity, architecture, design patterns, and development process through iterative Q&S cycles before writing any code.

Deliverables:

- Project kick-off brief defining platform targets, engineering practices, and interface goals.
- Four rounds of Q&S exploring: naming, modularity, hot path, platform priority, frontend approach, backend language, documentation, license, contribution model, AI agent scope, runtime architecture, concurrency model, state persistence, inter-module communication, module ordering, double-buffer layout, JSON schema, walking skeleton scope, and CI strategy.
- Living documents created: [architecture.md](../developer-guide/architecture.md), [design.md](../developer-guide/architecture.md), [implementation.md](../developer-guide/deploy.md), [standards-and-guidelines.md](../developer-guide/standards.md).

**Definition of Done:** all four Q&S cycles answered and folded into the relevant documents; a phased implementation plan ready for Sprint 2.

### Result

All four Q&S cycles completed. Key decisions recorded across four living documents. The combined scope from Q&S 4 was larger than one sprint, producing the phased plan that Sprints 2-10 execute.

### Retrospective

The four Q&S cycles established the following decisions (each linked to the document where it is recorded in full):

**Q&S 1 — Identity and scope:**

1. Project name — **projectMM** (MoonModules), temporary. *[Backlog](index.md#backlog)*
2. Unit of modularity — **Module** (not "nodes and noodles"). *[Architecture](../developer-guide/architecture.md), [Design](../developer-guide/architecture.md)*
3. Hot path — all active Module loops driven as fast as possible. *[Architecture](../developer-guide/architecture.md)*
4. Platform priority — ESP32, PC, rPi as peer targets; PC first for fast iteration. *[Architecture](../developer-guide/architecture.md)*
5. Frontend — no framework; HTML/CSS/JS driven by JSON metadata. *[Design](../developer-guide/architecture.md)*
6. Backend language — C/C++ confirmed. *[Design](../developer-guide/architecture.md)*
7. Documentation — MkDocs confirmed. *[Implementation](../developer-guide/deploy.md)*
8. License — GPL-3.0 for now. *Applied to repository*
9. Contribution model — open community from the start. *[Standards and Guidelines](../developer-guide/standards.md)*
10. AI agents — code generation (Claude Code), PR review (CodeRabbit), tool-agnostic. *Development Process*

Additional: test/simulation tooling, candidate libraries, ESP-IDF vs Arduino, installer, REST/MQTT, Supersync — folded into docs or [Backlog](index.md#backlog).

**Q&S 2 — Runtime architecture:**

1. Module naming — **Module** confirmed as the single concept. *[Design](../developer-guide/architecture.md#naming-the-unit-module)*
2. Entry domain — light control, with strict separation of light-specific code. *[Architecture](../developer-guide/architecture.md)*
3. Concurrency — producer/consumer model with double buffering. *[Architecture](../developer-guide/architecture.md#concurrency-model)*
4. Inter-module communication — still open (constraint: fast, small, hot-path compatible). *[Architecture](../developer-guide/architecture.md#inter-module-communication)*
5. State persistence — LittleFS on ESP32; pub/sub needed. *[Architecture](../developer-guide/architecture.md#state-persistence)*
6. Hot-reload — class-based: memory in `setup()`, freed in `teardown()`. *[Design](../developer-guide/architecture.md#module-lifecycle)*
7. JSON schema — schema-first, generic interpreter. *[Design](../developer-guide/architecture.md#ui-description--json-from-the-backend)*
8. Frontend serving — runtime always serves the frontend. *[Design](../developer-guide/architecture.md#frontend-approach)*
9. Mobile — responsive web UI; native apps use REST/MQTT. *[Design](../developer-guide/architecture.md#frontend-approach)*
10-14. First contribution targets, AI/human readability, repository move, primary dev platform, ESP-IDF vs Arduino — recorded in respective docs.

**Q&S 3 — Platform abstraction and walking skeleton:**

1. PAL design — two decoupled axes (ESP-IDF/Arduino; ESP32/rPi/PC). *[Implementation](../developer-guide/architecture.md#platform-abstraction-layer)*
2. Inter-module communication — channels array with blending for hot-path bulk data. *[Architecture](../developer-guide/architecture.md#inter-module-communication)*
3. State pub/sub — parked (three candidates documented). *[Backlog](index.md#backlog)*
4. Module ordering — sequential ordered list, optionally refined by predecessors/successors. *[Architecture](../developer-guide/architecture.md#module-ordering-and-connections)*
5. Hot path budget — soft target 20 ms/50 Hz; log-only enforcement for now. *[Architecture](../developer-guide/architecture.md#tick-rate-and-budget)*
6. Double-buffer layout — dynamically sized at startup. *[Architecture](../developer-guide/architecture.md#inter-module-communication)*
7. First demo scope — scheduler + one effect + one output driver + web UI. *[Implementation](../developer-guide/deploy.md)*
8. Standards and Guidelines document written. *[Standards and Guidelines](../developer-guide/standards.md)*

Additional: Electron as PC target, comparison with Tasmota/WLED/MoonLight/ESPHome, Home Assistant/Matter/Zigbee integration — folded into docs or Backlog.

**Q&S 4 — Walking skeleton design:**

1. Generic shared-data — typed key/value table with fixed-size slots. *[Architecture](../developer-guide/architecture.md#inter-module-communication)*
2. Supersync — parked. *[Backlog](index.md#backlog)*
3. Walking skeleton data flow — 2D sine producer, channels array of RGB structs, previewer consumer, double buffer. *[Implementation](../developer-guide/deploy.md)*
4. JSON schema v0.1 — slider/color/select controls, versioned. *[Design](../developer-guide/architecture.md)*
5. Module manifest — name only to start; tags/capabilities later. *[Design](../developer-guide/architecture.md)*
6. PC output driver — WebGL previewer in served frontend. *[Implementation](../developer-guide/deploy.md)*
7. CI matrix — PC macOS + one ESP32 build. *[Implementation](../developer-guide/deploy.md#ci)*
8. Measurement harness — cycle counter on ESP32, `steady_clock` on PC, behind PAL. *[Implementation](../developer-guide/deploy.md)*
9. Definition of done for a Module — tests, doc page, JSON schema, footprint. *[Standards and Guidelines](../developer-guide/standards.md#definition-of-done-for-a-module)*
10. Footprint budgeting — automated CI report with delta-vs-main. *[Standards and Guidelines](../developer-guide/standards.md#footprint-budgeting)*

Additional: doctest as the test framework. *[Implementation](../developer-guide/deploy.md)*

---

## Sprint 2 — Hello, Scheduler

### Scope

**Goal:** the smallest thing that proves the toolchain works end to end.

- A `main` entry point on PC that prints `"projectMM hello"` and exits.
- Project layout frozen: `src/core/`, `src/modules/`, `src/frontend/`, `tests/`, `docs/modules/`.
- CMake build for PC (macOS).
- PlatformIO build for `esp32dev`, producing a binary that boots and logs `"projectMM hello"` over UART.
- doctest wired in; one trivial test runs and passes in CI on both targets.
- GitHub Actions workflow building both targets and running the PC test suite.
- Doc page: `docs/modules/index.md` placeholder + a short "how to build" page.

**Definition of Done:** a green CI run on a fresh clone, no Modules yet.

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 1 total, +1 new, 1 assertion |
| PC fps | — |
| ESP32 fps | — |
| ESP32 RAM | 4.2% (13 724 B / 327 680 B) |
| ESP32 Flash | 10.9% (142 569 B / 1 310 720 B) |

Delta vs previous sprint: First code sprint — toolchain, CI, and project layout established from scratch; one trivial scheduler test passes on both targets.

CI green (commit `4d853d9`). Build logs: [build-pc.log](https://github.com/ewowi/projectMM/blob/main/build-logs/build-pc.log), [build-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/build-esp32.log). Git hooks auto-installed via CMake (PC) and PlatformIO `extra_scripts` (ESP32).

### Retrospective

Clean first pass — no design questions raised. The toolchain, CI, and project layout are confirmed working. Ready to add the first Module.

---

## Sprint 3 — Module Lifecycle

### Scope

**Goal:** one Module the scheduler can call.

- `Module` base class with `setup()`, `loop()`, `teardown()`.
- Scheduler that registers Modules, calls `setup()` once, `loop()` in a tight cycle, `teardown()` on shutdown.
- A single **HelloModule** that increments a counter in `loop()` and logs every N ticks.
- Hot-path measurement harness (cycle counter on ESP32, `steady_clock` on PC) reporting per-Module ms and FPS to the log.
- doctest: create/setup/loop-N/teardown cycle asserts zero residue.
- Doc page for HelloModule.

**Definition of Done:** HelloModule runs on both targets and timings are printed.

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | — (timing harness sprint; test count not separately tracked from Sprint 4) |
| PC fps | ~196 K fps (1 000 ticks) |
| ESP32 fps | ~314 fps (1 000 ticks) |
| ESP32 RAM | 4.2% (13 828 B / 327 680 B) |
| ESP32 Flash | 11.4% (149 025 B / 1 310 720 B) |

Delta vs previous sprint: +104 B RAM, +6 456 B Flash — SineEffectModule + PreviewModule added; ESP32 sine computation over 16×16 grid costs 3.2 ms avg per tick.

4 doctest cases, 14 assertions, all passing ([run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log)). PC timing table in [run-pc.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-pc.log). ESP32: ~314 fps (SineEffectModule dominates), RAM 4.2%, Flash 11.4% ([run-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-esp32.log)).

### Retrospective

The Module lifecycle and timing harness work as expected. ESP32 performance is very high for a single trivial module. No design issues surfaced — ready to add real pixel data.

---

## Sprint 4 — Pixel Pipeline

### Scope

**Goal:** producer/consumer hand-off with real pixel data.

- Plain `RGB` struct (no FastLED yet).
- Channels array type, allocated in `setup()`, freed in `teardown()`, dynamically sized.
- Layer metadata struct with `width` and `height` (2D only; 3D later).
- **SineEffectModule** (producer) — writes a 2D sine pattern into its channels array.
- **PreviewModule** (consumer) — reads from the producer's channels array via pointer hand-off. No UI yet; just logs a frame checksum.
- Double-buffer wiring so producer and consumer can run on separate threads/cores.
- doctest: sine output is deterministic for fixed inputs; consumer sees the buffer the producer wrote.
- Doc pages for both Modules.

**Definition of Done:** producer and consumer run in parallel and the consumer's checksum matches the producer's frame.

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | — (architectural analysis sprint; same test count as Sprint 3) |
| PC fps | ~196 K fps (1 000 ticks, SineEffectModule + PreviewModule) |
| ESP32 fps | ~314 fps (1 000 ticks) |
| ESP32 RAM | 4.2% (13 828 B / 327 680 B) |
| ESP32 Flash | 11.4% (149 025 B / 1 310 720 B) |

Delta vs previous sprint: No footprint change vs Sprint 3 — sprint produced architectural decisions and doc updates, not new code; five design decisions recorded for Sprint 5+.

7 doctest cases, 23 assertions, all passing ([run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log)). PC: SineEffectModule ~203 K fps, PreviewModule ~6.5 M fps ([run-pc.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-pc.log)). ESP32: SineEffectModule ~257 fps (3.9 ms, FPU sine over 16x16), PreviewModule ~48 K fps; RAM 4.2%, Flash 11.4% ([run-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-esp32.log)).

### Retrospective

Running three modules together surfaced four architectural questions the walking-skeleton spec did not answer. This retrospective is a **docs-only analysis** — each topic gets a summary below and a pointer to the document where the decision is recorded.

**1. Module configuration and lifetime — ModuleManager vs Scheduler**

`main.cpp` currently hardcodes the module list. Production users will add, remove, and reorder modules at runtime. Decision: introduce a **ModuleManager** module that owns the persistent config (JSON), instantiates modules, and calls `scheduler.add()`. The Scheduler stays a minimal execution engine. Also introduces **system modules** (always loaded) vs **application modules** (user-configured) as a lifecycle property. See [architecture.md — ModuleManager](../developer-guide/architecture.md#module-kinds-and-the-modulemanager).

**2. Module arguments — Controls and data flow**

`SineEffectModule` takes constructor arguments, which won't work under UI-driven config. Decision: split parameters into **controls** (persisted, UI-mutable) and **data-flow inputs** (provided by other modules via Layers). Modules are **default-constructible**. See [design.md — Module Controls and Data Flow](../developer-guide/architecture.md#module-controls-and-data-flow).

**3. RGB, Channel, and the Layer concept**

`RGB.h` and `Channel.h` are domain-specific (light) but live in `src/core/`, violating the "core knows nothing about LEDs" rule. Decision: introduce **ProducerLayer** and **ConsumerLayer** module types that own channels arrays. `RGB` and `Channel` move to `src/modules/layer/`. See [architecture.md — Inter-module Communication](../developer-guide/architecture.md#inter-module-communication).

**4. Dependency wiring — PreviewModule should not hold a SineEffectModule**

`PreviewModule` holds a `SineEffectModule*` — too tightly coupled. Decision: introduce a **blend step** on ConsumerLayer that combines all ProducerLayers. `PreviewModule` reads from a ConsumerLayer, never from a specific effect. See [architecture.md — Inter-module Communication](../developer-guide/architecture.md#inter-module-communication).

**5. Module state — persistence and change notification**

No mechanism to save module state across restarts or notify other modules of changes. Decision: each Module owns a JSON-serializable **state blob**; the runtime persists it and propagates changes via **publish/subscribe**. See [architecture.md — State Persistence](../developer-guide/architecture.md#state-persistence).

---

## Sprint 5 — Layer Refactor

### Scope

**Goal:** remove domain-specific types from `src/core/` and replace direct module references with Layer references.

- Create `src/modules/layer/`. Move `RGB.h` and `Channel.h` there.
- Introduce `ProducerLayer` and `ConsumerLayer` module types.
- Refactor `SineEffectModule` to write into a ProducerLayer instead of holding its own buffers.
- Refactor `PreviewModule` to read from a ConsumerLayer instead of holding a `SineEffectModule*`.
- `ConsumerLayer::loop()` blends all registered ProducerLayers into its own channels array.
- doctest: blend math with one and multiple producers; zero-residue on layer teardown; `PreviewModule` sees the blended result.
- Doc pages for `ProducerLayer` and `ConsumerLayer`. Update `SineEffectModule` and `PreviewModule` pages.

**Definition of Done:** the Sprint 4 demo still runs end-to-end, but routed through layers, and no module holds a pointer to a concrete sibling module type.

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 3 total, +3 new, 9 assertions |
| PC fps | ~434 K fps (1 000 ticks) |
| ESP32 fps | ~245 fps (10 000 ticks) |
| ESP32 RAM | 4.2% (13 892 B / 327 680 B) |
| ESP32 Flash | 11.4% (150 041 B / 1 310 720 B) |

Delta vs previous sprint: +64 B RAM, +1 016 B Flash — ProducerLayer and ConsumerLayer added; ConsumerLayer blend adds ~78 µs per tick (16×16 grid).

13 test cases, 86 assertions, all passing. PC tick rate ~434 K fps (5 modules). `RGB` and `Channel` live in `src/modules/layer/`; `src/core/` contains no domain types. Logs: [run-pc.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-pc.log), [run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log).

### Retrospective

The Layer refactor went cleanly. Two follow-up needs emerged:

- **Memory introspection logging** — extend the scheduler to report total/used/free memory alongside timing metrics.
- **Automated health checks** — per-module state reporting for automated testing (prove frame data flows end-to-end without GUI).

Both addressed in Sprint 6.

---

## Sprint 6 — Runtime Introspection

### Scope

**Goal:** extend the runtime's observability beyond timing — add memory logging and automated health checks.

**Part A — Memory and Filesystem Logging:**

- Scheduler collects memory stats each tick: total/used/free for RAM, plus PSRAM on ESP32.
- Filesystem stats: total/used/free capacity (LittleFS on ESP32, `statvfs` on PC/rPi).
- Platform abstraction layer provides a unified API for platform-specific implementations.
- doctest: memory reporting; zero-residue on teardown.

**Part B — Automated Health Checks:**

- Each Module declares a **health check** — a lightweight state snapshot logged periodically (default: every 10 s for the first 60 s after boot).
- Example: `SineEffectModule` reports frame checksum and tick count; `PreviewModule` reports the checksum of the last blended frame.
- Configurable interval via `setHealthInterval()`.
- doctest: health check serialization, interval timing, zero-residue on teardown.

**Definition of Done:** `scheduler.printTimings()` includes a memory summary line; running the test suite produces a machine-readable log proving frame data flows from SineEffectModule to ConsumerLayer to PreviewModule.

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 17 total, +8 new (Part A: 3, Part B: 5), 54 assertions |
| PC fps | ~360 K fps (1 000 ticks, Part A); unchanged in Part B |
| ESP32 fps | ~244 fps (10 000 ticks) |
| ESP32 RAM | 4.3% (14 156 B / 327 680 B) |
| ESP32 Flash | 12.3% (160 757 B / 1 310 720 B) |

Delta vs previous sprint: +264 B RAM, +10 716 B Flash across both parts — memory/filesystem introspection added in Part A (+160 B / +1 020 B); health check infrastructure added in Part B; per-module `char[64]` health buffer is a noted cost (~64 B/module).

**Part A:** 3 new doctest cases. PC output now shows filesystem usage in `printTimings()`.

**Part B:** 5 new doctest cases (17 total, 54 assertions). `HEALTH module=SineEffectModule tick=N checksum=M` output verified on PC and ESP32 (~10 s intervals). `Module Sizes` table printed alongside timings (ESP32: SineEffectModule 84 B, PreviewModule 84 B, ProducerLayer 32 B, ConsumerLayer 56 B). ESP32 flash +1 020 B, RAM +160 B; health check buffer (~64 B/module) noted in [Backlog](index.md#backlog).

### Retrospective

Observability is now solid for automated testing. The per-module `char[64]` health buffer is a known cost — acceptable at current module count, tracked in the Backlog for when module count grows. Ready to tackle configuration management.

---

## Sprint 7 — ModuleManager and Persistence

### Scope

**Goal:** remove the hardcoded module list from `main.cpp`.

- **ModuleManager** module: reads JSON config from filesystem, instantiates modules by type name, loads control defaults, wires Layer references, calls `scheduler.add()`.
- **Type registry:** factory keyed by module type name, populated at link time (`REGISTER_MODULE()` macro).
- System vs application module separation — minimum subset of system modules (just ModuleManager itself for now).
- `main.cpp` reduces to: create Scheduler, create ModuleManager, add it, run.
- Initial JSON config ships SineEffectModule + ProducerLayer + ConsumerLayer + PreviewModule.
- **Per-Module state persistence:** each Module exposes a JSON state blob; ModuleManager loads it before `setup()` and writes it back on teardown.
- doctest: TypeRegistry create/unknown-type; `setProps` correctness; `loadState`/`saveState` round-trip; ModuleManager loads config and wires pipeline.

**Definition of Done:** editing the JSON config to remove `SineEffectModule` removes it from the running system on the next start.

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 24 total, +7 new, 72 assertions |
| PC fps | ~175 K fps (1 000 ticks) |
| ESP32 fps | ~248 fps (7 000 ticks) |
| ESP32 RAM | 4.3% (14 024 B / 327 680 B) |
| ESP32 Flash | 15.3% (200 069 B / 1 310 720 B) |

Delta vs previous sprint: −132 B RAM, +39 312 B Flash — ArduinoJson + LittleFS + ModuleManager + TypeRegistry code drove a +39 KB flash jump; the RAM reduction is linker section reordering.

7 new doctest cases (24 total, 72 assertions, all passing — [run-tests.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-tests.log)). PC: modules loaded from `modules.json`, tick rate ~175 K fps, state persisted to `state/sine1.json` and `state/preview1.json` ([run-pc.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-pc.log)). ESP32: modules loaded from LittleFS, tick rate ~248 fps, RAM 34.2 KB (9.7%), Flash 200 KB (15.3%), FS 12 KB (0.9%) ([run-esp32.log](https://github.com/ewowi/projectMM/blob/main/build-logs/run-esp32.log)).

**Note:** live control mutation (through the ModuleManager API) requires the pub/sub + debounce path and is addressed in Sprint 9. What is in place here is load-on-startup / save-on-teardown — enough to prove the persistence plumbing works.

### Retrospective

ModuleManager and TypeRegistry work as designed. The following design decisions were made for upcoming sprints:

1. **HTTP server library** — ESP32: ESPAsyncWebServer (callback-based, proven in MoonLight). PC/rPi: cpp-httplib (single-header, no build deps, WebSocket built-in). *[Implementation](../developer-guide/architecture.md#http-server-and-websocket)*
2. **addControl pattern** — direct-pointer binding: `addControl(variable, name, type, min, max)` stores the variable's address; `setControl` writes through without JSON overhead per tick; `virtual onUpdate(key)` hook for reactions. *[Design](../developer-guide/architecture.md#control-declaration-and-direct-pointer-access)*
3. **setControl and debounce placement** — `setControl`/`addControl` on `StatefulModule` (per-module); debounce timer in `ModuleManager` (the orchestrating layer that owns filesystem interaction). *[Design](../developer-guide/architecture.md#control-declaration-and-direct-pointer-access), [Architecture](../developer-guide/architecture.md#state-persistence)*
4. **Frontend serving** — HTML/CSS/JS compiled into the binary via `frontend_bundle.h`. ESP32 uses PROGMEM, PC/rPi use string literal. *[Implementation](../developer-guide/deploy.md)*
5. **Pixel data transport** — binary WebSocket frames with 5-byte header (frame type, width, height) + raw RGB bytes. *[Architecture](../developer-guide/architecture.md#pixel-data-transport)*

---

## Sprint 8 — Control Schema and Key/Value Store

### Scope

**Goal:** two foundational data structures (control schema + KV store) and a second effect module proving inter-module communication — no networking yet.

**Part A — Control schema declaration:**

- `addControl(variable, name, type, min, max)` on `StatefulModule` — stores variable address and schema descriptor.
- `setControl(key, value)` writes through the stored pointer.
- `virtual onUpdate(const char* key)` — no-op hook for modules that react to changes.
- `getSchema(JsonObject)` generates versioned JSON schema (`"schema": "0.1"`).
- `SineEffectModule` and `PreviewModule` adopt `addControl`.
- doctest: schema round-trip, `setControl` write-through.

**Part B — Key/value store:**

- Fixed-capacity table in `src/core/` with typed slots (`float`, `uint8_t`, `bool`).
- API: `kvSet<T>(key, value)`, `kvGet<T>(key, T default)`, `kvExists(key)`.
- Keys hashed for fast lookup; lock-free reads, spinlock writes.
- doctest: get/set per type, unknown key default, table-full, zero-residue.

**Part C — BrightnessModifierModule (second effect):**

- Reads a `float` brightness scalar from KV store each `loop()`, applies it to a sine wave in a second ProducerLayer.
- `SineEffectModule` publishes the scalar to KV each tick.
- Both ProducerLayers blend into ConsumerLayer; PreviewModule logs combined checksum.
- `ConsumerLayer.setInput` updated to accept `"source"`, `"source2"`, etc. for multi-producer wiring.
- doctest: two modules share a KV value; changing value changes blended output; zero-residue.

**Definition of Done:** schema JSON generated correctly, `setControl` updates live fields, KV table passes its suite, and the walking skeleton runs with two effects — all without a running HTTP server.

### Result

**Result (cumulative at end of Sprint 8, including Part C):**

| Metric | Value |
|--------|-------|
| Tests | 59 total, +34 new (Part A+B: 26, Part C: 8), 199 assertions |
| PC fps | ~282 K fps (1 000 ticks) |
| ESP32 fps | ~146 fps (1 000 ticks, two sine effects) |
| ESP32 RAM | 4.4% (14 280 B / 327 680 B) |
| ESP32 Flash | 15.6% (203 973 B / 1 310 720 B) |

Delta vs previous sprint: +256 B RAM, +3 904 B Flash — `addControl`/`setControl`/`getSchema` + KvStore code (+2 784 B Flash in Part A+B); BrightnessModifierModule added (+1 120 B Flash in Part C). Per-module `sizeof` grew from ~84 B to ~312 B (embedded `controls_[8]` array); two concurrent sines halve ESP32 tick rate (~282 → ~146 fps).

**Part A+B:** 26 new doctest cases (51 total, 172 assertions). `addControl`/`setControl`/`getSchema` on `StatefulModule`; `KvStore` singleton in `src/core/`; all type round-trips, default-return, table-full, and zero-residue verified. ESP32: tick rate ~282 fps (Part A+B alone), RAM 35.3 KB (10.0%), Flash 202 KB (15.5%).

**Part C:** 8 new doctest cases (59 total, 199 assertions). `BrightnessModifierModule` added; KV pipeline confirmed: `HEALTH module=BrightnessModifierModule tick=1 brightness=1.00`. ESP32: tick rate ~146 fps (two sine effects), RAM 35.4 KB (10.0%), Flash 204 KB (15.6%).

Doc pages: [key-value.md](../modules/core/key-value.md), [brightness-mod-module.md](../modules/modifiers/brightness-mod-module.md).

### Retrospective

The following design decisions were made for the frontend sprints:

1. **Frontend technology** — plain HTML/CSS/JS confirmed. Smallest flash footprint; no build toolchain. Svelte 5 and CDN alternatives parked. *[Design](../developer-guide/architecture.md#frontend-approach)*
2. **Navigation structure** — flat list for now; richer navigation deferred until >10 modules. *[Implementation](../developer-guide/deploy.md)*
3. **Schema `category` field** — added to module schema: `"effect"`, `"modifier"`, `"layout"`, `"driver"`, `"system"`. Cheap non-breaking addition now; retrofitting later would be a breaking change. *[Design](../developer-guide/architecture.md)*
4. **Other schema changes** — none expected before first browser client. Version stays `"0.1"`.
5. **Live control values on page load** — deferred; shows last-saved value for now. *[Backlog](index.md#backlog)*
6. **Multi-browser conflict** — last-write-wins for now; resolved by WebSocket push in Sprint 10.
7. **Source maps** — deferred. *[Backlog](index.md#backlog)*
8. **CMake auto-rebuild** — acceptable to trigger manually for now. *[Backlog](index.md#backlog)*
9. **Svelte build pipeline** — parked with the Svelte alternative.

---

## Sprint 9 — HTTP Server and Frontend

### Scope

**Goal:** the first human-visible interaction — open a URL, see module controls, change a slider, have it persist.

- **HTTP server bootstrap:** ESPAsyncWebServer on ESP32; cpp-httplib on PC/rPi. Server started in `main.cpp` / `setup()` after the Scheduler.
- **Embedded frontend:** plain HTML/CSS/JS compiled into `frontend_bundle.h`. HTTP handler serves the bundle from memory on `GET /`.
- **REST endpoints:** `GET /api/modules` returns the schema array. `POST /api/modules/{id}/controls/{key}` body `{"value": ...}` calls `setControl`, triggers debounce, returns updated state.
- **Debounce + write coalescing:** ModuleManager tracks dirty flag + timer per module; filesystem flush after 500 ms idle window.
- **Schema `category` field:** `getSchema` adds `"category"` to each module's JSON.
- **Frontend layout:** flat list — one card per module showing name, category, and controls.
- **Slider initial values:** populated from schema `value` field (last-saved from `state/<id>.json`).
- doctest: schema serialization including `category`; `setControl` propagates and survives restart.

**Definition of Done:** opening the served URL shows SineEffectModule and BrightnessModifierModule with their controls; moving a slider mutates the live output and persists across a restart.

### Result

**Result:**

| Metric | Value |
|--------|-------|
| Tests | 70 total, +11 new, 241 assertions |
| PC fps | ~282 K fps (1 000 ticks) |
| ESP32 fps | ~134 fps (1 000 ticks) |
| ESP32 RAM | 11.2% (36 716 B / 327 680 B) |
| ESP32 Flash | 49.7% (651 313 B / 1 310 720 B) |

Delta vs previous sprint: +22 692 B RAM, +447 340 B Flash — WiFi stack + LwIP (~250 KB), ESPAsyncWebServer (~120 KB), AsyncTCP (~60 KB), embedded HTML bundle + HTTP routing code (~17 KB); tick rate unchanged (HTTP server on a separate thread).

Flash jumped +447 KB from Sprint 8 (203 973 B to 651 313 B). Breakdown: WiFi stack + LwIP (~250 KB), ESPAsyncWebServer (~120 KB), AsyncTCP (~60 KB), embedded HTML bundle + HTTP routing code (~17 KB). Tick rates unchanged — HTTP server runs on a separate thread/task.

### Retrospective

The first visible frontend works. The 447 KB flash jump is significant (nearly 50% of ESP32 flash budget consumed) but expected — the WiFi stack and HTTP library are one-time costs. Future sprints adding features on top of this will have much smaller deltas. Multi-browser conflict handling deferred to Sprint 10 (WebSocket push).

---

## Sprint 10 — WebSocket, Pixel Preview, and Footprint CI

### Scope

**Goal:** make the frontend live (no polling), render the pixel output in WebGL, and automate footprint reporting in CI.

**Part A — WebSocket live state push:**

- WebSocket endpoint (`/ws`). On connect, sends full state of all modules. Each tick (debounced ~20 ms), pushes state update JSON with per-module timings and current control values.
- Pub/sub wiring: ModuleManager callback on Scheduler tick; serialises state and broadcasts. Modules remain unaware of WebSocket.

**Part B — Binary pixel frame:**

- ConsumerLayer snapshot method. After each tick, sends binary WebSocket frame: 5-byte header (type `0x01`, width LE16, height LE16) + raw RGB bytes row-major.
- Frontend WebGL canvas: `Uint8Array` to `gl.texImage2D`, textured quad. Scales from 16x16 to 128x128+.

**Part C — Automated footprint CI report:**

- GitHub Actions step builds `esp32dev` and extracts flash + heap from ELF/map file.
- Delta computed against cached `main` build.
- PR check annotation: green (within budget), yellow (within 5%), red (over).
- Budget baseline: Flash <= 1 MiB, static RAM <= 64 KiB.

**Definition of Done:** the browser shows the sine wave rendering live in WebGL alongside timing figures at ~50 Hz; every PR shows a footprint annotation with correct delta figures.

### Result

**Result (cumulative at end of Sprint 10):**

| Metric | Value |
|--------|-------|
| Tests | 85 total, +15 new (Part A+B), 284 assertions |
| PC fps | ~304 K fps (1 000 ticks) |
| ESP32 fps | ~145 fps at 1 000 ticks (stabilises at ~126–133 fps under WiFi + WebSocket load) |
| ESP32 RAM | 11.3% (36 984 B / 327 680 B) |
| ESP32 Flash | 51.7% (677 325 B / 1 310 720 B) |

Delta vs previous sprint: +268 B RAM, +26 012 B Flash — WsServer code ~13 KB (SHA1 + base64 + raw TCP on PC; AsyncWebSocket framing on ESP32), frontend WebGL + WebSocket JS ~13 KB; Part C (CI tooling) adds no source changes.

**Part A+B:** 15 new tests / 85 total (284 assertions). PC tick rate ~304 K fps (unchanged — WsServer on background threads). ESP32: ~145 fps at 1 000 ticks, stabilising at ~126-133 fps under WiFi + WebSocket load. Static RAM 36 984 B (11.3%), Flash 677 325 B (51.7%) — delta from Sprint 9: +268 B RAM, +26 012 B Flash. Flash breakdown: WsServer code ~13 KB, frontend WebGL + WebSocket JS ~13 KB. Runtime RAM 98.7 KB / 314.7 KB (31.4%), FS 20.0 KB / 1.4 MB (1.4%). Module sizeof total 1 736 B (unchanged). Live browser control confirmed: slider changes persisted mid-run.

**Part C:** No source code changes — CI workflow and tooling only. `scripts/esp32_footprint.py` parses build logs, loads baseline JSON from GitHub Actions cache, writes Markdown table to `$GITHUB_STEP_SUMMARY`. See [standards-and-guidelines.md — Footprint Budgeting](../developer-guide/standards.md#footprint-budgeting).

### Retrospective

Release 1 is complete. The proof of concept demonstrates:

- Cross-platform module runtime (PC + ESP32) with ~85 automated tests
- Producer/consumer pixel pipeline with double-buffered blending
- JSON-driven control schema with direct-pointer binding
- Inter-module communication via key/value store
- HTTP server with embedded frontend and live WebSocket push
- WebGL pixel preview rendering at ~50 Hz
- Automated footprint CI reporting

**What went well:**

- The iterative Q&S process front-loaded design decisions, avoiding costly rework during implementation.
- The hot path stayed clean throughout — HTTP/WebSocket never touched the scheduler thread.
- doctest + CI caught regressions early; no phase broke a previous phase's tests.

**What to improve:**

- Flash budget is at 51.7% after just the proof of concept. Real LED drivers and more effects will push this further. Need to watch closely.
- The ESP32 tick rate (~130 fps under load) is adequate for 50 Hz output but leaves limited headroom for more complex effects.
- The `controls_[8]` array adds ~224 B per module statically — fine at 6 modules, worth revisiting at scale.

**Ready for Release 2:** FastLED integration, real LED output, rPi build, and the features tracked in the [Backlog](index.md#backlog).
