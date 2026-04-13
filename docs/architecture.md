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

## Open Architectural Questions

- **Inter-module communication.** Shared buffers, typed message bus, or pull-based dependency graph? Constraint: fast and small, hot-path compatible. This is the single biggest architectural decision still open.
- **Module ordering and connections.** How do Modules declare execution dependencies — ordered list, graph, or implicit data flow?
- **State pub/sub implementation.** What is the lightest correct publish/subscribe mechanism that fits within ESP32 flash/heap constraints?
