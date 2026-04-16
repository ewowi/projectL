# projectMM — Architecture

> This document describes the *structure* of the system: its components, their boundaries, and how they fit together across platforms. Decisions about *how* a component is implemented live in [design.md](design.md); decisions about *how we build and ship* live in [implementation.md](implementation.md).

---

## Scope

projectMM is a module runtime. Its job is to schedule small units of work (Modules) and move their output to real-world I/O as fast as possible, on platforms ranging from a classic ESP32 to a desktop PC.

---

## High-level Components

```
+--------------------------------------------------------------+
|                         Frontend                             |
|  (HTML/CSS/JS, renders JSON UI descriptions from Modules)    |
+----------------------------^---------------------------------+
                             | HTTP / WebSocket
+----------------------------v---------------------------------+
|                      Control Interfaces                      |
|           REST  |  MQTT  |  WebSocket  |  (future)           |
+----------------------------^---------------------------------+
                             |
+----------------------------v---------------------------------+
|                      Module Runtime (Core)                   |
|                                                              |
|   Scheduler  |  Module Registry  |  UI Description Store     |
|                                                              |
|                        Hot Path                              |
|   [ Module A .loop() ] -> [ Module B .loop() ] -> [ I/O ]    |
+----------------------------^---------------------------------+
                             |
+----------------------------v---------------------------------+
|                    Platform Abstraction                      |
|  GPIO  |  Net (Art-NET / DDP / E1.31)  |  FS  |  Audio  |  Light drivers  |
+----+-----------------------+-----------------------+---------+
     |                       |                       |
+----v------+         +------v-----+         +-------v------+
|  ESP32    |         |    rPi     |         |     PC       |
+-----------+         +------------+         +--------------+
```

### Module Runtime (Core)

The core is small, portable C/C++. It owns:

- The **Scheduler** — walks a registered list of Modules each tick, calls `setup()` once on load, `loop()` repeatedly while active, and `teardown()` on unload. Records per-Module timings. Knows nothing about JSON, persistence, or module kinds — configuration is handled by the [ModuleManager](#module-kinds-and-the-modulemanager), which is itself a Module that uses the Scheduler's public API.
- The **hot path** — the deterministic sequence that runs every tick.
- The **UI description store** — collects and serves the JSON UI descriptions that Modules publish.

**Strict domain-agnostic rule.** The core knows nothing about LEDs, audio, or sensors. Domain knowledge — including types like `RGB` and `Channel` — lives in domain-specific Modules (for lights, in [Layer](#layers--producerlayer-and-consumerlayer) modules), not in `src/core/`.

### Modules

A Module is the unit of extensibility. Each Module:

- Implements `setup()`, `loop()`, and `teardown()`.
- Is **default-constructible** — configuration is injected via [controls and data-flow inputs](design.md#module-controls-and-data-flow) before `setup()`, never via constructor arguments.
- Publishes a JSON description of its controls and state.
- May declare inputs and outputs that connect it to other Modules (see [Inter-module Communication](#inter-module-communication) below).
- **Owns its state.** Each Module has a JSON-serializable state blob — controls plus any runtime fields the Module chooses to expose. The runtime persists this blob to the filesystem on change and restores it on load, and propagates changes to subscribers (the frontend, other Modules, external transports) through a lightweight [publish/subscribe mechanism](#state-persistence). Modules do not read or write the filesystem directly for their own state, and do not call subscribers directly — they mutate their state field and the runtime does the rest.

Light effects, light layouts and drivers (GPIO-based and network), audio processors, sensor readers, and network bridges are all Modules. The runtime treats them identically.

### Module kinds and the ModuleManager

Modules come in two lifecycle kinds. The distinction is a **scheduling and configuration property**, not a subclass — both kinds implement the same `Module` interface.

- **System modules** are loaded automatically after initial flash, regardless of user configuration. Examples: AP/WiFi bring-up, system status, firmware update, and the `ModuleManager` itself. These are always present, and a freshly-flashed device must be usable with only system modules running.
- **Application modules** are the user-configurable set: light effects, Layers, drivers, sensors. Their presence and ordering is controlled by a persistent configuration document, not by source code.

The **ModuleManager** is a system module that owns the persistent application configuration (JSON document on the filesystem), instantiates application modules from it via a type registry, injects their controls from storage, wires their data-flow inputs (see [Inter-module Communication](#inter-module-communication)), and calls `scheduler.add()` on each during its own `setup()`. Runtime add/remove is a later concern; initial scope is boot-time configuration.

**Implemented in [Release 1, Sprint 7](development/release-01.md#sprint-7-modulemanager-and-persistence).** [`src/core/ModuleManager.h`](https://github.com/ewowi/projectMM/blob/main/src/core/ModuleManager.h) drives a three-pass `setup()`:

1. **Create** — parse `state/modulemanager.json`; for each entry call `TypeRegistry::create(type)` then `setProps(props)`.
2. **Wire** — resolve `"inputs"` references by id; call `setInput(key, sourceModule)` for each connection.
3. **State + register** — load `state/<id>.json` if present (calls `loadState()`), then `scheduler.add()`.

`teardown()` serialises each module's state to `state/<id>.json` (via `saveState()`), then keeps the `owned_` unique_ptr list alive until the Scheduler finishes calling teardown on each module. `owned_.clear()` happens at the start of the next `setup()`.

**TypeRegistry** ([`src/core/TypeRegistry.h`](https://github.com/ewowi/projectMM/blob/main/src/core/TypeRegistry.h)) maps type-name strings to zero-argument factory functions. Modules self-register via the `REGISTER_MODULE(TypeName)` macro in [`src/modules/ModuleRegistrations.cpp`](https://github.com/ewowi/projectMM/blob/main/src/modules/ModuleRegistrations.cpp), which is compiled directly into each executable (not into the `core` static library) to prevent the linker from dead-stripping the static initializers.

**Config file format** (`state/modulemanager.json`): a JSON object with a `"modules"` array. Each entry has `"id"`, `"type"`, optional `"props"` (construction-time parameters), optional `"inputs"` (data-flow wiring by module id), optional `"parent_id"`, and optional `"core"`. Array order is the scheduler execution order. The file is written automatically on first structural change (add/remove module) and on shutdown; on a fresh device it does not pre-exist and the module list starts empty.

```json
{"modules": [
  {"id": "producer1", "type": "ProducerLayer",    "core": 1, "props": {"width": 16, "height": 16}},
  {"id": "sine1",     "type": "SineEffectModule", "core": 1, "parent_id": "producer1",
   "props": {"frequency": 1.0}, "inputs": {"layer": "producer1"}},
  {"id": "consumer1", "type": "ConsumerLayer",    "core": 1, "props": {"width": 16, "height": 16},
   "inputs": {"source": "producer1"}},
  {"id": "preview1",  "type": "PreviewModule",    "core": 1, "parent_id": "consumer1",
   "inputs": {"source": "consumer1"}}
]}

**State files** live at `state/<id>.json` alongside the running binary (or in LittleFS root on ESP32). The `state/` directory is created automatically on first write.

**ModuleManager and Scheduler are kept separate.** The [Scheduler](#module-runtime-core) stays a minimal execution engine that knows nothing about JSON, persistence, or module kinds. The ModuleManager is a Module like any other and uses the Scheduler's public `add()` / remove API. This layering is an explicit decision, not an accident: it keeps the Scheduler trivially testable and makes "modules managing modules" a module-level concern. Whether to later consolidate the two, or to let the ModuleManager fully replace the Scheduler, is deferred until real workloads give us a reason. See [Release 1, Sprint 4 — Retrospective](development/release-01.md#sprint-4-pixel-pipeline).

**Open design question — should ModuleManager be a StatefulModule?** Currently `ModuleManager` is a plain class, not a `StatefulModule` subclass. Making it one would mean:
- "Everything is a module" holds universally — ModuleManager is visible in the UI like any other module
- Its controls could include `module_count` (display), add/remove buttons, hot-reload toggle
- Its config lives at `state/modulemanager.json`, consistent with all other state files
- Bootstrapping is unchanged: `main.cpp` creates ModuleManager directly (not via TypeRegistry) and calls `mm.setup()`, which self-registers into the Scheduler — the same pattern as today

The main tension: ModuleManager *creates* all modules; making it a peer of what it manages is conceptually recursive. In practice this is resolved cleanly — `main.cpp` constructs it before anything else, so there is no circular dependency at runtime.

**Decision (confirmed): make ModuleManager a StatefulModule in Sprint 5.** The consistency benefit ("everything is a module", UI visibility, uniform state file layout) outweighs the mild conceptual awkwardness. See [design.md — Module Hierarchy](design.md#module-hierarchy-and-master-detail) and [Release 2 Sprint 5](development/release-02.md#sprint-5--dynamic-module-management).

### Dynamic Module Management (Runtime Add/Remove) {#dynamic-module-management}

`state/modulemanager.json` is the **persistent configuration** — it describes which modules exist and is the on-disk mirror of the running module list. It is not the only mechanism for changing the configuration. At runtime, modules can be added and removed without reflashing.

**Why this matters:**
- Users should be able to add or remove effects, layouts, and drivers from the UI without editing JSON.
- Some modules are inherently dynamic: a ProducerLayer (parent) should be able to create or destroy the effect modules (children) it drives. A ConsumerLayer should control its layout/driver children. A NetworkManager should be able to bring up or tear down an EthernetModule at runtime.
- Some modules are permanently required on a given platform (e.g. `SystemInfoModule` on all platforms); others are platform- or hardware-conditional (e.g. `WiFiModule` is irrelevant on PC, rPi, and ESP32 boards without WiFi). Permanence is a per-module property, not a per-category rule.

**Ownership model:** ModuleManager always owns all modules via `unique_ptr`. Runtime addition and removal go through ModuleManager — no module creates another module by directly calling `new`. Parent modules request child creation/destruction through the ModuleManager API.

**`state/modulemanager.json` is the persistence layer.** When a module is added or removed at runtime, the change is written to `state/modulemanager.json` immediately. The file is the on-disk view of the running configuration, not a read-once startup script.

**Master-detail relationships (MoonLight pattern):** In [MoonLight](https://moonmodules.org/MoonLight/develop/architecture/), a Layer module owns one or more effect modules, and each effect can own one or more sub-effects. The parent module defines the child's props and wiring; the parent's `setup()` / `teardown()` drives the children's lifecycle. projectMM carries this pattern forward:

```
ProducerLayer (parent)
  └─ SineEffectModule (child, created by parent)
  └─ AnotherEffect   (child, created by parent)

ConsumerLayer (parent)
  └─ LEDDriverModule (child, created by parent)

NetworkManager (parent)
  └─ EthernetModule  (child, created on demand)
```

**Implementation status:** `state/modulemanager.json` is loaded at boot (Release 2, Sprint 5). Runtime `addModule()` / `removeModule()` API on `ModuleManager` is implemented with REST endpoints (`POST /api/modules`, `DELETE /api/modules/<id>`). The `permanent` flag (set by module self-declaration) gates `removeModule` — permanent modules cannot be removed at runtime. `parent_id` support for hierarchy display is implemented (Release 2, Sprint 6). Parent-driven child lifecycle (parent drives children's `loop()`) is a later step. See also [design.md — Module Hierarchy](design.md#module-hierarchy-and-master-detail).

### Module Footprint Budget {#module-footprint-budget}

projectMM is designed for a system where **the module count grows without bound** — tens or hundreds of modules, each with a UI, each persisted, each contributing to flash and heap. The per-module footprint must stay minimal so the platform can support that scale.

**Design targets per module (ESP32 classic as the tightest platform):**

| Resource | Target | Notes |
|---|---|---|
| Static sizeof | ≤ 64 B (base) + owned buffers | Base struct cost after lazy `controls_` allocation (Release 2 Sprint 1c). Buffer-owning modules (ProducerLayer, ConsumerLayer) add their pixel arrays, but that cost is proportional to pixel count, not module count. |
| `controls_` side-table | `n_controls × 28 B` (32-bit), allocated once in `setup()`, freed in `teardown()` | Allocated lazily in steps of 4. A module with 2 controls costs 4 × 28 B = 112 B. |
| Flash per module | ≤ 2 KB typical | Effect module: ~1–2 KB. System module (SystemInfoModule with 18 controls): ~1–3 KB. |
| Hot-path allocation | 0 B | Strictly enforced. All allocations in `setup()`, not `loop()`. |

**Scalability principles:**
- Modules that hold no buffers (pure effect, modifier, system) should have a static sizeof under 64 B on 32-bit. `SineEffectModule` is 28 B; `BrightnessModModule` is 24 B — use these as reference points.
- The `controls_` side-table is the main variable cost per module. Minimize control count; prefer a few composable controls over many fine-grained ones.
- String identity fields (`char[]` buffers baked into the struct) are expensive. Prefer `const char*` pointing to PROGMEM / string literals where the string is static.
- When the module count exceeds ~10, audit the cumulative `controls_` heap cost via the Scheduler's `printSizes()` output.

See [Design — Module Footprint and Scalability](design.md#module-footprint-and-scalability) for the design rules and [build-and-run-02.md](development/build-and-run-02.md) for measured values at each sprint.

### Hot Path

The hot path is the sequence executed every scheduler tick:

1. Run `loop()` for each active Module, in a defined order.
2. Flush output drivers (e.g. push pixel buffers to LED strips or network light controllers (Art-NET, DDP, E1.31), write audio frames to an audio device).

The hot path is **measured and budgeted**. A Module that blows its budget is a bug, not a feature request. Timings are exposed to the frontend so regressions are visible.

#### Tick rate and budget

**Tick rate** is the frequency at which the hot path completes one full cycle — all active Module `loop()` calls plus flushing output drivers — expressed in Hz (cycles per second) or equivalently as a frame time in milliseconds. For light output this maps directly to frame rate; for audio it maps to buffer processing rate.

**Default policy: run as fast as possible.** MoonLight's experience sets the working target: roughly **20 ms per frame (50 Hz)** is the threshold at which lights look smooth to the eye and is easily met in most cases. projectMM inherits this as a soft target rather than a scheduled rate. There is no enforced per-Module time slice yet.

**Measurement.** Each Module's `loop()` is timed with a high-resolution timer (`esp_timer_get_time()` on ESP-IDF, `std::chrono` on PC). The scheduler accumulates min/max/average per Module per second and publishes these as part of each Module's state JSON, so the frontend can show a live performance panel. Regressions become visible without a debugger.

**Enforcement is deliberately deferred.** Log-only is the current default. Skip-on-overrun, soft caps, and hard caps are tracked as options for a later cycle once we have real workloads to measure against — see [Open Architectural Questions](#open-architectural-questions).

### Module Ordering and Connections

Modules execute in a defined order each tick. The initial model is a **sequential ordered list** — the same approach used in MoonLight, with the order reorderable from the UI.

Each Module may additionally declare a small table of **successors** (Modules that must run after it) and/or **predecessors** (Modules that must run before it). The scheduler uses these to refine the sequential order into a valid execution sequence. The tables are fixed-size and small, keeping the scheduler's ordering pass cheap enough for the hot path.

This is a minimum viable ordering mechanism. A richer dependency-graph model is possible later if it is needed — see [Open Architectural Questions](#open-architectural-questions).

### Inter-module Communication

Modules exchange two kinds of data:

- **Hot-path bulk data** (pixel buffers, audio frames, sensor windows) — passed through **Layer modules** (see below). A Layer owns a channels array and is itself a Module. Producers write into a ProducerLayer; consumers read from a ConsumerLayer, which blends all ProducerLayers during its own `loop()`. This replaces the earlier "every module owns a channels array" sketch and is the model carried forward from MoonLight in refined form.
- **Generic typed values** (control parameters, shared scalars, small structs) — passed through a **typed key/value table** with fixed-size slots. This is the minimum viable replacement for MoonLight's ad-hoc [SharedData](https://github.com/MoonModules/MoonLight/blob/9a8b914eab3ce3007ca04acbd97402629d5c9ccc/src/MoonBase/Nodes.h#L175): rich enough to cover known cases, small and predictable enough for the hot path. A richer mechanism is only added if a real Module proves it is needed.

**Constraint:** fast and small, hot-path compatible. No dynamic allocation on the hot path itself; allocation happens in `setup()`.

#### Layers — ProducerLayer and ConsumerLayer {#layers--producerlayer-and-consumerlayer}

A **Layer** is a Module whose job is to own a channels array and mediate bulk data between other Modules. Effects never hold pointers to each other and never allocate their own pixel buffers; they write into, or read from, a Layer. The Layer concept replaces the phase 3 design where every effect module owned its own double buffer and consumers held pointers to specific producers.

Two concrete subtypes (working names, subject to rename):

- **ProducerLayer** — the destination for an effect's output. An effect declares which ProducerLayer it writes into; the ProducerLayer owns the pixel buffer. Multiple ProducerLayers can coexist — e.g. one per effect, or one per functional group of effects.
- **ConsumerLayer** — the source for a driver or preview module. A ConsumerLayer owns its own channels array and, during its `loop()`, blends the channels of all active ProducerLayers into it. Drivers and preview modules read from a ConsumerLayer. Multiple ConsumerLayers can coexist — for example one for RGB output and one for RGBW, if the same effect set needs to be rendered into different output formats.

**Why blending lives on the ConsumerLayer.** It keeps the Scheduler agnostic (no special "blend step" phase) and co-locates the blending logic with the layer that owns the output buffer. The alternative — a dedicated Blender module — is kept as an option if blending ever needs cross-layer awareness.

**Domain scope.** Layers are a lights-domain concept. `RGB` and `Channel` live in the Layer module's files, not in `src/core/`. A future audio or sensor domain introduces its own equivalent (e.g. `AudioLayer` with a sample buffer) — the runtime stays domain-agnostic.

**Hierarchy (parked).** Whether a Layer can contain other Modules — an effect-tree rather than a flat list — is tracked as a future question. Not needed for the minimum viable set.

#### Double-buffer layout

The buffer shared between producers and consumers is **dynamically sized at startup**, based on the active configuration (e.g. the declared pixel count). Dynamic sizing lets small devices with few LEDs keep as much heap free as possible, while larger installations scale up without recompilation.

The producer/consumer double-buffer (see [Concurrency Model](#concurrency-model)) is owned by the Layer, not by individual effects or drivers.

### Platform Abstraction

A thin layer that exposes GPIO, networking, filesystem, audio I/O, and light output drivers (GPIO-based and network) with the same API across platforms where possible. Modules depend on this layer, not on the raw platform.

### Control Interfaces

External tools control a projectMM instance through:

- **REST** for request/response control and introspection.
- **MQTT** for pub/sub, including inter-instance coordination.
- **WebSocket** for the frontend's live state stream.

### Frontend

A static HTML/CSS/JS bundle served by the runtime. It fetches each active Module's JSON UI description and renders controls from it. The frontend is not per-Module code — it is a generic interpreter. See [design.md](design.md) for the rationale.

The frontend can also be hosted externally (e.g. a desktop companion that talks to one or more projectMM instances over REST/MQTT). This is a design-time option, not a runtime mode.

### Pixel Data Transport {#pixel-data-transport}

For bulk pixel data (ConsumerLayer → frontend WebGL previewer), the runtime sends **binary WebSocket frames** — raw RGB bytes with a small fixed header:

| Offset | Size | Content |
|---|---|---|
| 0 | 1 byte | Frame type (0x01 = pixel frame) |
| 1 | 2 bytes | Width (little-endian uint16) |
| 3 | 2 bytes | Height (little-endian uint16) |
| 5 | width × height × 3 bytes | RGB pixels, row-major |

At 16×16 = 256 pixels the frame is 773 bytes. At 128×128 = 16 384 pixels it is 49 157 bytes — well within a single WebSocket frame and fast enough to sustain 50 Hz on both ESP32 (ESPAsyncWebServer) and PC (cpp-httplib).

**Rationale:** JSON encoding of the same data is 3–5× larger on the wire and requires parsing before upload to a WebGL texture. A typed binary frame maps directly to a `Uint8Array` → `gl.texImage2D` call in JS with no intermediate conversion. This scales to future resolutions (e.g. 512×512) without a protocol change — only the frame payload grows.

---

## Platform Targets

| Platform | Role | Notes |
|---|---|---|
| PC (Linux/macOS/Windows) | Primary development and iteration target | Fast build/test loop; no flashing |
| Raspberry Pi | Production target when ESP32 CPU is insufficient | Same binary shape as PC where possible |
| ESP32 classic (D0WDQ5) | Tightest embedded target — budget baseline | 320 KB heap, 1.3 MB app flash. Every feature is costed against this. |
| ESP32-S3 (N16R8) | Primary production embedded target | PSRAM support, USB-OTG, faster CPU. Same core binary as classic. First physical S3 board: N16R8 (16 MB flash, 8 MB PSRAM). |
| ESP32-P4 | High-performance embedded target | Dual-core Xtensa LX9 @ 400 MHz, hardware JPEG/H264. Requires ESP-IDF 5.x (pioarduino platform). |

All three are peer targets. A Module that only makes sense on one platform (e.g. a GPIO driver on ESP32) declares that constraint; the runtime skips it on others.

**Classic ESP32 as the budget floor.** Every new feature is measured against the classic ESP32's budget. A feature that fits on classic fits everywhere. Modules that require PSRAM or ESP32-S3/P4 specifics declare so in their manifest (future: `"platforms"` field in the module schema). The CI matrix (see [implementation.md](implementation.md#multi-board-ci)) tests at minimum one classic ESP32; S3 and P4 are added as runners become available.

---

## Inter-instance Synchronization (Supersync)

*Architectural placeholder — detailed design deferred.*

Multiple projectMM instances can discover each other and coordinate at several levels:

- **Mirror** — one instance passively follows another's output.
- **Control** — one instance issues control changes to others.
- **Group control** — one instance controls a group of instances as a unit.
- **Shared processing** — instances divide work across a synchronized clock domain, inspired by drone swarms.

Open questions:

- Discovery: mDNS, MQTT broker, explicit config?
- Clock sync: PTP, NTP, or a custom lightweight scheme?
- Failure handling: what happens when a member of a synchronized group drops out mid-frame?
- Security: authentication between instances.

---

## Concurrency Model

projectMM adopts a **producer/consumer** model for the hot path:

- **Producers** (effect Modules) run their `loop()` on one core/thread and write into a shared output buffer.
- **Consumers** (driver Modules) flush that buffer to real-world I/O on another core/thread.
- A **double buffer** between producers and consumers lets both sides run in parallel without blocking each other.

On ESP32 (dual-core), the goal is to exploit both Xtensa LX6 cores — the WiFi/BLE stack occupies Core 0 by default, leaving Core 1 for the application. The question is how to split Module work across them.

### Multi-core Strategy: MoonLight model vs. advanced model

**MoonLight's approach (proven, simpler):** all producer (effect) Modules run on Core 1; all consumer (driver/output) Modules run on Core 0. The atomic `Channel*` hand-off between ProducerLayer and ConsumerLayer provides the synchronisation point. This is what [MoonLight does in practice](https://moonmodules.org/MoonLight/develop/architecture/) — see also [MoonLight main.cpp](https://github.com/MoonModules/MoonLight/blob/main/src/main.cpp) for the `xTaskCreatePinnedToCore` calls. On PC and rPi the same split maps to two threads.

**Advanced model (our target):** per-Module `"core"` assignment in `state/modulemanager.json` — any Module can be pinned to any core. This allows finer-grained load balancing as Module count grows (e.g. pin a compute-heavy SineEffectModule to Core 1 and a fast BrightnessModModule to Core 0 to avoid head-of-line blocking). The `Scheduler` already stores a `cores_` vector alongside `modules_`; dispatch via `xTaskCreatePinnedToCore` is the missing piece.

**Current state (Release 2, Sprint 4):** `"core"` is parsed and stored but not yet dispatched — all Modules run on Core 1. The infrastructure is in place; FreeRTOS dispatch is the next step. See [Release 2 backlog](development/index.md#deferred-features) and [Sprint 4 retrospective](development/release-02.md#sprint-4--multi-core-execution).

**Pragmatic path forward:** start with the MoonLight producer/consumer split (proven, two tasks, simple hand-off), then generalise to per-Module core assignment once the simpler model runs stably. Do not try to solve the general case first.

On PC and rPi, `std::thread` with one thread per `"core"` group replaces `xTaskCreatePinnedToCore`. The `cores_` vector is the same on all platforms; only the dispatch mechanism differs.

---

## State Persistence

Module state (settings, presets, runtime values a Module chooses to expose) must survive restarts on all platforms and must be observable by other parts of the system as it changes.

- **Filesystem:** LittleFS on ESP32; standard filesystem paths on rPi and PC. One JSON document per Module (or a consolidated document owned by the ModuleManager — decided in implementation).
- **Ownership.** Each Module owns its state blob. The runtime (via the [ModuleManager](#module-kinds-and-the-modulemanager)) is responsible for loading the blob before `setup()`, persisting changes to disk, and notifying subscribers. Modules never touch the filesystem directly for their own state.
- **State change notification:** a lightweight publish/subscribe mechanism propagates changes from any source (UI, REST, MQTT, another Module, the Module itself) to all subscribers. Subscribers include the frontend (via WebSocket), other Modules that depend on the value, and external transports. The prior implementation in MoonLight relied on ESP32-sveltekit's StatefulService (see [MoonLight StatefulService](https://moonmodules.org/MoonLight/statefulservice/#stateful-service)), which was correct but resource-heavy. A lighter-weight replacement is an open design task.
- **Write coalescing.** Rapid mutations (e.g. a slider drag) must not produce one filesystem write per tick. The runtime batches writes with a short debounce; the exact policy is decided alongside the first real UI-driven change in iteration 7 phase 6.

---

## Related Projects

projectMM is not the only open-source runtime for modular work on small devices. The table below maps the overlap and the gap we think justifies a new project.

| Project | Primary domain | Platforms | Extensibility model | Overlap with projectMM | Where they differ |
|---|---|---|---|---|---|
| **projectMM** | Light control (entry), generic loop-driven processes | ESP32, rPi, PC | Modules with `setup`/`loop`/`teardown`, JSON-described UI, hot-path scheduler | — | Cross-platform peer targets from day one; runtime is domain-agnostic |
| [Tasmota](https://github.com/arendst/tasmota) | Home automation firmware for ESP-based devices | ESP8266, ESP32 | Drivers and "commands" compiled in; rules engine for behavior | JSON / MQTT control surface, component-style extensibility, ESP focus | MCU-only; firmware-per-device model; no PC/rPi peer runtime; home-automation-shaped |
| [WLED](https://github.com/Atuline/WLED) / [WLED-MM](https://github.com/MoonModules/WLED-MM) | LED effects on ESP32 | ESP8266, ESP32 | Usermods | Effect Modules, JSON UI | LED-specific; MCU-only |
| [MoonLight](https://github.com/MoonModules/MoonLight) | LED effects + Nodes runtime | ESP32 (S3, P4) | Nodes on a hot path | Node/Module concept, schema-driven UI — **direct predecessor** | MCU-only; bound to ESP32-sveltekit; separate Module and Node concepts |
| [ESPHome](https://esphome.io/) | Home automation firmware, YAML-generated | ESP8266, ESP32 | YAML config generating C++ at build time | Device-side modularity | YAML-generated build, not a runtime Module system; no PC/rPi |

**The gap we address:** a runtime whose Module shape is generic enough to cover lights, audio, and sensors, with **PC, rPi, and ESP32 as peer targets** from commit #1, and a frontend that scales from an MCU serving its own UI up to a desktop companion. Tasmota and ESPHome are excellent firmware generators for home automation; WLED and MoonLight are excellent LED runtimes; none of them are both.

## Integration with Home Automation Ecosystems

projectMM is a runtime, not a home-automation hub. Integration with the wider IoT world happens at the **Control Interfaces** layer and through Modules, keeping the core untouched.

| Ecosystem | Integration path | Status |
|---|---|---|
| **Home Assistant** | MQTT (native HA discovery topics) and/or REST endpoints. A projectMM instance appears as a device with entities per Module. | Target — first integration |
| **Matter** | A Matter bridge Module, or a separate bridge process, exposing projectMM Modules as Matter endpoints. Matter's device-type model maps well to Module JSON schemas. | Exploratory |
| **Zigbee** | Out of scope for the runtime itself. A companion bridge (e.g. Zigbee2MQTT) feeds data into projectMM over MQTT. | Via MQTT only |
| **Art-NET / DDP / E1.31** | First-class light output protocols, handled by driver Modules in the platform abstraction layer. | Core scope |
| **Generic REST / WebSocket** | Always available — every Module's JSON state is addressable. | Core scope |

**Principle:** protocols live in Modules or in Control Interfaces, never in Module business logic. A lighting effect Module does not know whether it is driven by a web UI, Home Assistant, or another projectMM instance. This is the same separation that makes the runtime testable on PC without hardware.

---

## Open Architectural Questions

- **Richer module dependency graph.** The successors/predecessors table covers the minimum viable case. Whether we need a full dependency graph with implicit data-flow ordering is an open question, to be answered by real workloads.
- **Hot path budget enforcement.** Log-only is the default. Whether to add skip-on-overrun, soft caps, or hard caps depends on whether real workloads produce misbehaving Modules we cannot fix at the source.
- **State pub/sub implementation.** Parked until we hit real constraints — see [Backlog](development/index.md#backlog).
