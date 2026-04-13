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

- The **Module registry** — which Modules are loaded, their IDs, metadata, and lifecycle state.
- The **scheduler** — calls `setup()` once on load, `loop()` repeatedly while active, and `teardown()` on unload.
- The **hot path** — the deterministic sequence that runs every tick.
- The **UI description store** — collects and serves the JSON UI descriptions that Modules publish.

The core knows nothing about LEDs, audio, or sensors. Domain knowledge lives in Modules.

### Modules

A Module is the unit of extensibility. Each Module:

- Implements `setup()`, `loop()`, and `teardown()`.
- Publishes a JSON description of its controls and state.
- May declare inputs and outputs that connect it to other Modules (mechanism TBD — see [design.md](design.md)).

Light effects, light layouts and drivers (GPIO-based and network), audio processors, sensor readers, and network bridges are all Modules. The runtime treats them identically.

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

- **Hot-path bulk data** (pixel buffers, audio frames, sensor windows) — passed through a **channels array** on each producer and consumer, with a blending step that combines multiple producer layers into a single consumer input. This is the model proven in MoonLight and is carried forward.
- **Generic typed values** (control parameters, shared scalars, small structs) — passed through a shared data mechanism. MoonLight's [SharedData](https://github.com/MoonModules/MoonLight/blob/9a8b914eab3ce3007ca04acbd97402629d5c9ccc/src/MoonBase/Nodes.h#L175) is the starting reference; a cleaner replacement is an open design task.

**Constraint:** fast and small, hot-path compatible. No dynamic allocation on the hot path itself; allocation happens in `setup()`.

**Double-buffer layout.** The buffer shared between producers and consumers is **dynamically sized at startup**, based on the active configuration (e.g. the declared pixel count). Dynamic sizing lets small devices with few LEDs keep as much heap free as possible, while larger installations scale up without recompilation.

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

---

## Platform Targets

| Platform | Role | Notes |
|---|---|---|
| PC (Linux/macOS/Windows) | Primary development and iteration target | Fast build/test loop; no flashing |
| Raspberry Pi | Production target when ESP32 CPU is insufficient | Same binary shape as PC where possible |
| ESP32 (classic / S3 / P4) | Primary embedded target | Must run the base system within classic ESP32 flash/heap budget |

All three are peer targets. A Module that only makes sense on one platform (e.g. a GPIO driver on ESP32) declares that constraint; the runtime skips it on others.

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

On ESP32 (dual-core), producers are pinned to one FreeRTOS core and consumers to the other. On PC and rPi, they run on separate threads. This model was proven in MoonLight (see [MoonLight architecture](https://moonmodules.org/MoonLight/develop/architecture/)) and is carried forward.

---

## State Persistence

Module state (settings, presets) must survive restarts on all platforms.

- **Filesystem:** LittleFS on ESP32; standard filesystem paths on rPi and PC.
- **State change notification:** a lightweight publish/subscribe mechanism propagates changes from any source (UI, REST, MQTT, another Module) to all subscribers. The prior implementation in MoonLight relied on ESP32-sveltekit's StatefulService (see [MoonLight StatefulService](https://moonmodules.org/MoonLight/statefulservice/#stateful-service)), which was correct but resource-heavy. A lighter-weight replacement is an open design task.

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

- **Generic shared-data mechanism.** The channels array handles hot-path bulk data well. A cleaner replacement for MoonLight's ad-hoc SharedData is still needed for generic typed values — fast, small, hot-path compatible.
- **Richer module dependency graph.** The successors/predecessors table covers the minimum viable case. Whether we need a full dependency graph with implicit data-flow ordering is an open question, to be answered by real workloads.
- **Hot path budget enforcement.** Log-only is the default. Whether to add skip-on-overrun, soft caps, or hard caps depends on whether real workloads produce misbehaving Modules we cannot fix at the source.
- **State pub/sub implementation.** Parked until we hit real constraints — see [Parking Lot](iterations.md#parking-lot).
