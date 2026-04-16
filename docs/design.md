# projectMM — Design

> This document captures the *how and why* of specific design decisions. The structural view is in [architecture.md](architecture.md); build and toolchain decisions are in [implementation.md](implementation.md).

---

## Module Lifecycle

We adopt the Arduino-style lifecycle because it is simple, widely understood, and maps cleanly to both MCU and desktop runtimes.

| Phase | Called | Purpose |
|---|---|---|
| *construction* | Once, by the [ModuleManager](architecture.md#module-kinds-and-the-modulemanager) via a type registry | Default-constructible only — no parameters |
| *control injection* | Once, after construction, before `setup()` | ModuleManager loads persisted control values (or defaults) into the Module |
| *wiring* | Once, after control injection, before `setup()` | ModuleManager wires data-flow inputs (Layer references, etc.) |
| `setup()` | Once, when the Module is loaded | Allocate buffers, register UI description, subscribe to inputs, acquire resources |
| `loop()` | Repeatedly, as long as the Module is active | Do the work — produce output, read sensors, drive pixels |
| `teardown()` | Once, when the Module is unloaded | Release every resource acquired during `setup()` |

**Invariant:** after `teardown()`, the Module has zero live allocations and zero registered callbacks. A Module that leaks on teardown is a bug, not a trade-off.

**Rationale:**

- `setup()` / `loop()` is a mental model our target audience already knows (Arduino, PlatformIO, ESP-IDF's `app_main` pattern).
- Explicit `teardown()` is the lesson learned from WLED-MM and MoonLight, where dynamic module removal was painful because cleanup was an afterthought.
- A uniform lifecycle means the scheduler is trivially testable: create, setup, loop-N-times, teardown, assert no residue.
- **Hot-reload confirmed:** Modules are loaded and unloaded at runtime without restarting. Memory is claimed in `setup()` and freed in `teardown()`, meaning only active Modules consume memory — a significant advantage on constrained devices.
- **Default-constructible** is a hard rule: constructor arguments cannot be the source of runtime-configurable values, because at runtime those values come from a JSON config file and the UI, not source code. See [Module Controls and Data Flow](#module-controls-and-data-flow).

---

## Module Controls and Data Flow

A Module's runtime-configurable state has two sources, and they are kept distinct:

- **Controls** are values a *user* can change — through the UI, REST, MQTT, or any other control surface. They have defaults, are persisted by the [ModuleManager](architecture.md#module-kinds-and-the-modulemanager), survive restarts, and are described in the Module's JSON schema so the frontend can render them. Examples: `frequency` and `amplitude` on a sine effect, `zoom` on a previewer.
- **Data-flow inputs** are values a *Module* receives from another Module — typically through a [Layer](architecture.md#layers--producerlayer-and-consumerlayer). They are not user-editable; they are wired at load time. Examples: an effect's `width` and `height` come from the ProducerLayer it writes into; a driver's pixel buffer comes from the ConsumerLayer it reads from.

**Why the split matters.** Mixing the two leads to the constructor-argument trap: "just pass it in." Constructor arguments cannot be the source of either kind of value, because at boot the runtime does not yet know which Modules will exist, let alone what to pass them. Both controls and data-flow inputs must be settable on an already-constructed object. That is why Modules are [default-constructible](#module-lifecycle).

**Lifecycle.** The [ModuleManager](architecture.md#module-kinds-and-the-modulemanager) constructs each Module, then injects controls (from the persisted config or defaults), then wires data-flow inputs (resolving Layer references), then calls `setup()`. By the time `setup()` runs, every input the Module declared is in place — `setup()` never has to ask "do I have my config yet?"

**Declaration.** Each Module declares its controls and data-flow inputs by overriding methods on `StatefulModule` ([`src/core/StatefulModule.h`](https://github.com/ewowi/projectMM/blob/main/src/core/StatefulModule.h)), which extends `Module` with four virtual methods (all default to no-ops):

| Method | Called by | Purpose |
|---|---|---|
| `setProps(JsonObjectConst)` | ModuleManager, before `setup()` | Inject construction-time parameters from the `"props"` field in `state/modulemanager.json` |
| `setInput(key, Module*)` | ModuleManager, before `setup()` | Wire a named data-flow input (e.g. `"layer"` → `ProducerLayer*`) |
| `loadState(JsonObjectConst)` | ModuleManager, before `setup()` | Restore persisted controls from `state/<id>.json` |
| `saveState(JsonObject)` | ModuleManager, on `teardown()` | Serialise current controls to `state/<id>.json` |

`setProps` and `setInput` correspond to the controls / data-flow split above. `loadState` / `saveState` are the persistence hooks; the runtime (not the Module) owns reading and writing the file.

**Access.** Inside `loop()`, controls are read through plain class fields (e.g. `frequency_`), not through JSON lookups. This keeps the hot path free of allocation and map traversal: the ModuleManager writes the value through a stored pointer, the field holds the new value, the next `loop()` call reads it directly.

### Control Declaration and Direct-pointer Access {#control-declaration-and-direct-pointer-access}

Adapted from MoonLight's `addControl` / `updateControl` pattern ([Nodes.h](https://github.com/MoonModules/MoonLight/blob/9a8b914eab3ce3007ca04acbd97402629d5c9ccc/src/MoonBase/Nodes.h#L77), [PureFunctions.h](https://github.com/MoonModules/MoonLight/blob/9a8b914eab3ce3007ca04acbd97402629d5c9ccc/src/MoonBase/utilities/PureFunctions.h#L183)), projectMM uses **direct-pointer binding** to eliminate per-tick JSON lookups on the hot path:

- **`addControl(variable, name, type, min, max)`** — called in `setup()`. Registers the control in the module's JSON schema *and* stores the memory address of the class variable as an opaque pointer alongside the control descriptor.
- **`setControl(key, value)`** — called by the ModuleManager when a control change arrives (from UI, REST, or MQTT). Looks up the stored pointer by key, type-dispatches, and writes the new value directly into the class field. Optionally calls `onUpdate(key)`.
- **`virtual onUpdate(const char* key)`** — override to react when a specific control changes (e.g. recompute a derived lookup table after `frequency` is updated). Default is a no-op.

**Why direct-pointer binding:**
- `loop()` reads a plain `float frequency_` — zero JSON overhead per tick, no map lookup.
- Control metadata (label, min, max, type) lives only in the schema; it is not duplicated alongside the field.
- `saveState` / `loadState` iterate the registered control descriptors automatically, so modules do not manage serialisation by hand.
- The pattern is proven at scale in MoonLight and fits within the ESP32 heap budget.

**`setControl` placement:** `setControl` and `addControl` live on `StatefulModule`. Each module owns its control bindings; `StatefulModule` is the natural home because it already owns `loadState` / `saveState`.

**Debounce and write coalescing.** Slider drags produce many rapid `setControl` calls. Writing a JSON file per call would wear flash and block the hot path. The debounce timer lives in **ModuleManager** — the orchestrating layer that owns all filesystem interaction. After each `setControl` the ModuleManager starts (or resets) a short timer; the filesystem flush fires only when the timer expires without a new call. Individual modules are unaware of the debounce. See also [State Persistence](architecture.md#state-persistence).

---

## Module Footprint and Scalability {#module-footprint-and-scalability}

The system is designed to host **many modules simultaneously** — a production light rig may have 20–100 active modules, each with UI controls, persisted state, and hot-path execution. Footprint decisions made at module count = 7 must still be correct at module count = 100.

**Rules:**

1. **Start small, stay small.** Every new module is measured at implementation time via `classSize()` (static) and `heapSize()` (dynamic). A module larger than the reference points (`SineEffectModule` 28 B, `BrightnessModModule` 24 B) needs explicit justification. See [Architecture — Module Footprint Budget](architecture.md#module-footprint-budget) for targets.

2. **Lazy allocation over embedded arrays.** Fixed embedded arrays in structs are forbidden unless the size is strictly 1. The `controls_` refactor in Release 2 Sprint 1c is the canonical example: 16-slot embedded array → heap pointer grown on demand, saving ~444 B per module instance. Apply the same principle to any new container field.

3. **Control count is a footprint cost.** Each `addControl()` call allocates one `ControlDescriptor` (28 B on 32-bit) in the side-table. Prefer a few composable controls over many fine-grained ones. Read-only display fields (like `SystemInfoModule`'s 18 controls) are the main exception — they carry real value for observability. Keep effect and modifier modules to ≤ 4 controls where possible.

4. **String buffers belong in PROGMEM or are shared.** A `char[64]` field baked into a struct costs 64 B × N modules. Use `const char*` pointing to a string literal (goes to flash/PROGMEM) for labels and category strings. Only bake in a buffer when the string is dynamically computed and module-specific (e.g. `SystemInfoModule`'s `sdkVersion_[72]`). Apply the shared scratch buffer pattern (see [Backlog — Health check RAM](development/index.md#backlog)) when the buffer is only needed transiently.

5. **No hot-path allocations, ever.** `loop()` runs up to 50+ times per second. Any allocation there accumulates heap fragmentation and eventually causes OOM on constrained platforms. Allocate everything the module will ever need in `setup()`; free it all in `teardown()`.

6. **Footprint is measured, not estimated.** Every sprint that adds or changes modules records the footprint impact in `build-and-run-02.md` (or the equivalent release document). CI enforces this via the ESP32 footprint report on every PR.

**Scaling checkpoints:**

| Module count | Action |
|---|---|
| > 10 | Audit cumulative `controls_` heap via `printSizes()`; check if shared scratch buffer for `healthReport()` is warranted |
| > 20 | Profile WebSocket push cost — `getModulesJson()` iterates all modules; ensure it does not exceed the 500 ms push interval on ESP32 |
| > 50 | Consider paging or lazy-loading in the frontend; the flat module list becomes unwieldy (see [Backlog — Navigation structure](development/index.md#deferred-frontend-improvements)) |

---

## Module Hierarchy and Master-Detail {#module-hierarchy-and-master-detail}

Modules are not all equal peers. Some modules *own* others: a ProducerLayer owns its effect modules, a ConsumerLayer owns its drivers, a NetworkManager owns transport modules. This is the **master-detail pattern** carried forward from [MoonLight](https://moonmodules.org/MoonLight/develop/architecture/).

**Design decisions:**

- **ModuleManager is the sole owner.** Even child modules live in ModuleManager's `owned_` list. A parent module never holds a `unique_ptr` to a child — it holds the child's `id` string and requests lifecycle operations through the ModuleManager API.
- **Parent modules request, ModuleManager executes.** A parent calls `mm.addModule(type, id, props)` to create a child and `mm.removeModule(id)` to destroy it. The parent does not call `new` or `delete` directly.
- **`state/modulemanager.json` reflects runtime state.** When a module is added or removed at runtime, the change is persisted immediately. The file is always the on-disk mirror of the running configuration.
- **Permanence is per-module, not per-category.** `SystemInfoModule` is permanently required on every platform — it has no hardware dependency and removing it breaks observability. `WiFiModule` is only relevant on hardware that has WiFi (certain ESP32 variants); it is not present on PC, rPi, or WiFi-less ESP32 boards (which may use Ethernet instead). A module declares its own `permanent` flag; the `"system"` category is a UI grouping, not a lifecycle constraint.
- **Child lifecycle follows parent lifecycle.** When a parent module is torn down, it removes its children from ModuleManager before its own teardown completes. ModuleManager's teardown order must therefore support topological ordering (children before parents).

**Illustrative hierarchy:**

```
[state/modulemanager.json at boot]
  SystemInfoModule          (permanent on all platforms)
  WiFiModule                (present only on WiFi-capable hardware; not on PC/rPi/Ethernet-only boards)
  ProducerLayer "producer1" (parent, application)
    └─ SineEffectModule "sine1"   (child of producer1)
    └─ AnotherEffect    "fx2"     (child of producer1, added at runtime)
  ConsumerLayer "consumer1" (parent, application)
    └─ LEDDriverModule "driver1"  (child of consumer1)
```

**What the scope in [architecture.md](architecture.md#dynamic-module-management) covers** and what is deferred:
- **Sprint 5 (Release 2):** flat `addModule` / `removeModule` API on ModuleManager; REST endpoints for add/remove; `state/modulemanager.json` persistence. No parent-driven children yet.
- **Later:** parent modules requesting child creation/destruction; topological teardown order; UI panel for runtime module management per parent.

---

## Naming the Unit: "Module"

This document uses **Module**. It is the clearest term given our history (WLED usermods, MoonLight Nodes) and avoids collisions with "Process" (OS process) and "Task" (FreeRTOS task).

**Confirmed in iteration 2: everything is a Module.** MoonLight had two distinct concepts — Modules (menu-accessible functionality: effects, drivers, files, network, system) and Nodes (composable units executed on the hot path). projectMM unifies them under a single concept. The distinction between hot-path Modules and background Modules is a scheduling property, not a naming difference. Modules can declare ordering dependencies to control execution sequencing.

Caveats:

- C++20 has a language feature also called "module." This has not caused confusion in practice for projects that use both terms, but we note it.
- "Node" has historical weight from MoonLight but is also overloaded (Node.js, graph nodes).

---

## UI Description — JSON from the Backend {#ui-description--json-from-the-backend}

Each Module publishes a JSON document describing its controls. The frontend renders that document into a UI. No Module ships hand-written HTML.

**Why JSON-driven:**

- **One frontend, many Modules.** Adding a Module does not require frontend code.
- **Same frontend, many clients.** The same JSON can drive a web UI, a mobile UI, or a CLI.
- **Platform independence.** A Module's UI works the same whether the runtime is on ESP32, rPi, or PC.
- **Small footprint.** One generic interpreter beats N hand-coded forms for flash usage on MCU.

**What we learned from MoonLight:**

MoonLight already does this (a JSON schema interpreted by `Module.svelte`). The approach works. What did not work was the dependency on the full ESP32-sveltekit system — the entire framework stack (SvelteKit build output, bundled assets, runtime overhead) consumed most of the classic ESP32's flash and a significant share of heap before projectMM-style features got a byte.

### Schema Sketch (illustrative)

```json
{
  "id": "effect.rainbow",
  "name": "Rainbow",
  "controls": [
    { "type": "slider", "id": "speed", "label": "Speed", "min": 0, "max": 255, "default": 128 },
    { "type": "color",  "id": "base",  "label": "Base color", "default": "#ff0000" },
    { "type": "select", "id": "mode",  "label": "Mode", "options": ["wide", "narrow"] }
  ]
}
```

The real schema will grow (groups, conditional visibility, validation, live state) but we keep the surface small until a Module needs more.

**Schema-first confirmed.** The JSON schema is designed up front and generic interpreter code renders it. We do not start ad-hoc and formalize later.

### Schema v0.1 (walking skeleton)

For the first demo the schema surface is intentionally tiny:

- **Module identity:** `id`, `name`, `category`. Category follows the MoonLight taxonomy: `"effect"`, `"modifier"`, `"layout"`, `"driver"`, `"system"`. Added in [Release 1, Sprint 9](development/release-01.md#sprint-9-http-server-and-frontend) as a non-breaking field; future navigation structures group by it. Capabilities, platform constraints, and dependencies are added when the first Module actually needs them.
- **Control types:** `slider` (min/max/default), `color`, `select`. No conditional visibility, no groups, no validation.
- **State channel:** every Module publishes a live state JSON object over the WebSocket; the frontend re-renders on each push.
- **Per-Module timing:** `timing.min`, `timing.max`, `timing.avg` in milliseconds, populated by the scheduler. See [Hot path budget](architecture.md#tick-rate-and-budget).

The schema is **versioned from day one** (`schema: "0.1"`) so future changes are explicit. Renaming a control is a breaking change; adding a new field is not (see [Standards and Guidelines](standards-and-guidelines.md#json-schemas)).

---

## Frontend Approach

**Decision (confirmed, Release 1, Sprint 9):** **plain HTML/CSS/JS**, no framework, no build toolchain dependency. Reactivity is added only if measurement shows it is needed. Alternative technologies (Svelte 5, CDN widget libraries) are parked until the plain HTML frontend demonstrably cannot handle the required UI complexity — see [Backlog — Deferred frontend improvements](development/index.md#deferred-frontend-improvements).

**Rationale:**

- Frameworks (React, Svelte, Vue) solve the problem of synchronizing state with a hand-written DOM. If the DOM is *generated* from JSON, most of that problem evaporates.
- MoonLight's experience: the ESP32-sveltekit dependency — not Svelte itself — consumed most of a classic ESP32's flash and a significant share of heap. The framework stack as a whole was the problem, not the reactive model.
- A framework-free frontend is easier to serve from an MCU, easier to bundle into an installer on PC, and easier for a contributor to modify without learning a build toolchain.
- We keep the door open to adopting a small reactive library later if we identify specific UI patterns that hand-rolled JS handles poorly.

**What we borrow from Svelte/React without adopting them:**

- A declarative "here is the state, render it" model — implemented as a re-render when the WebSocket pushes new state.
- Component composition — implemented as JSON arrays of controls, rendered by a dispatch function.

**Serving model:** the runtime always serves the frontend — a request to the root URL returns the UI; REST API paths return JSON. External hosts (desktop companion, mobile app) can also connect to one or more instances. All state changes — whether from the UI, REST, MQTT, or another Module — are handled through the state model (see [State Persistence](architecture.md#state-persistence)).

**Mobile:** a responsive web UI with mobile detection that presents a simplified interface on small screens. Native apps communicate with the runtime over REST or MQTT.

**Open design question:** is there a cross-platform frontend library small enough to beat pure HTML/JS on footprint *and* developer ergonomics? Candidates and measurements will be evaluated in a later cycle.

### WebSocket Bandwidth Management — Browser Focus/Blur {#websocket-bandwidth-management}

The server pushes state and pixel frames continuously (~50 Hz). When the browser tab is in the background, the browser throttles JS timers but does not pause WebSocket delivery — frames pile up in the receive buffer and waste bandwidth and CPU on both sides.

**Decision:** the frontend should pause processing (and optionally close/reopen) the WebSocket when the page is hidden, and resume when it becomes visible again.

**Implementation:** use the [Page Visibility API](https://developer.mozilla.org/en-US/docs/Web/API/Page_Visibility_API):

```js
document.addEventListener('visibilitychange', () => {
    if (document.hidden) {
        // Option A (lightweight): stop processing incoming frames
        wsActive = false;
    } else {
        wsActive = true;
        // Optionally force a state refresh immediately on resume
    }
});
```

The server does not need to know about client visibility — the client simply discards or buffers frames while hidden. If bandwidth is a concern on ESP32, a more aggressive option is to close the WS connection when hidden and reconnect on focus; the existing reconnect backoff handles this gracefully.

*Pick up in:* backlog — see [Deferred frontend improvements](development/index.md#deferred-frontend-improvements).

---

## Backend Language

**Decision:** C/C++ for the backend.

**Rationale:**

- ESP32 is a first-class target. C/C++ is the path of least resistance for FreeRTOS, ESP-IDF, and the existing ecosystem (FastLED, ArduinoJson, etc.).
- C/C++ code can compile unchanged for PC and rPi, subject to the platform abstraction layer.
- The team has deep C/C++ experience.

**Open to alternatives in future cycles.** Rust has been suggested elsewhere in the community; we do not rule it out for individual components if it proves superior, but the core runtime is C/C++ for now.

---

## Control Surface

Modules do not talk to REST or MQTT directly. They publish JSON state and accept JSON control messages through the runtime. The runtime exposes those over whichever transport is enabled. This keeps transport and business logic separable and lets us add transports (e.g. gRPC) without touching Modules.

---

## Anti-Debt as a Design Constraint

Design decisions are evaluated not only on what they enable but on what they prevent. Specifically:

- **No implicit conventions.** If a contributor needs to know something, it is in a document or in a comment on the thing itself.
- **No dead code paths.** Features that "might be useful later" are not added until needed.
- **No frameworks we do not control the budget of.** A dependency that dictates our flash/heap ceiling is rejected unless we have an exit strategy.
- **No monolithic internals.** Each component is replaceable in isolation.

These rules will move into the Standards and Guidelines document once that document exists.

---

## Open Design Questions

Tracked in the [Backlog](development/index.md#backlog). The one that most affects design:

- Inter-module communication mechanism — see [Open Architectural Questions](architecture.md#open-architectural-questions)
