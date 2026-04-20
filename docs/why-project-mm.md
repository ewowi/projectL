# Why projectMM?

If you have been following the light-controller space for a while, you may know WLED — the popular open-source LED firmware. projectMM descends from that lineage, but it is a clean-sheet rebuild, not a fork. Here is the family tree:

**[WLED](https://github.com/Aircoookie/WLED) → [WLED-MM](https://github.com/MoonModules/WLED-MM) → [StarLight](https://github.com/ewowi/StarLight) → [MoonLight](https://github.com/MoonModules/MoonLight) → [projectMM](https://github.com/ewowi/StarLight)**

Each step was motivated by hitting a wall that the previous codebase could not break through. [MoonLight already explains why it exists](https://moonmodules.org/MoonLight/moonlight/overview/#why-build-moonlight-when-wled-already-exists). This page explains why we went one step further.

---

## What we learned from MoonLight

### Memory and flash on classic ESP32

MoonLight builds on [ESP32-SvelteKit](https://github.com/theelims/ESP32-sveltekit), a polished framework that delivered a great UI and stateful services out of the box. On S3 boards with PSRAM and ample flash it shines — but on classic ESP32 boards (no PSRAM, 4 MB flash) the framework's footprint left little room for effects. Keeping everything running on smaller boards was an ongoing balancing act.

### Living with a rich upstream

Forking ESP32-SvelteKit gave MoonLight a huge head-start. The trade-off is that diverging from upstream takes ongoing effort: every local change was marked (`// 🌙`) to survive a rebase, and as of today MoonLight is **1 271 commits ahead** of SvelteKit upstream. Some features (Ethernet, Async webserver) needed to wait for upstream to add them, or be carefully grafted in. For a project that moves as fast as MoonLight, that cadence became a constraint.

### Testing was an afterthought

Automated test scripts were added to MoonLight, but they could only verify trivial cases. Testing complex interactions meant restructuring code that was never designed with testing in mind — moving methods out of classes, breaking encapsulation, creating new bugs in the process.

### Effective single-maintainer open source

MoonLight is a community project in name but about 95 % of the work has been carried by one person. As more users report issues, keeping up becomes impossible — especially when an actively-developed system breaks things that worked the week before.

---

## What projectMM does differently

### Testing is load-bearing, not bolted on

The test suite is not a formality. It is the **primary safety net** for every line of code merged.

There are two complementary test types:

**Unit tests** run entirely on your PC. They compile the real C++ module code and exercise it directly — state transitions, control wiring, pixel output values, boundary conditions. No hardware required, results in seconds.

**Live tests** run against real devices over the network. A Python script calls the REST API — creates modules, sets props, reads health reports back — and verifies the results match expectations. No USB cable needed; the device just needs to be on the same WiFi.

Current numbers: **205 test cases / 1 008 assertions**, all green.

=== "Unit test examples"

    - `SineEffectModule - loop() output matches expected waveform at tick 5`
    - `DriverLayer - two EffectsLayers blend correctly`
    - `StatefulModule - loadState before setup() applies pending props after setup()`
    - `ModuleManager - hot-reload recreates module with same id, correct type`

    → Full list: [Unit Test Results](status/test-results.md)

=== "Live test examples"

    - Build a Ripples pipeline from scratch over REST; verify checksum changes over 5 ticks
    - Add a second EffectsLayer and confirm both effects run simultaneously
    - Resize GridLayout depth then width; confirm the pipeline resizes without crashing
    - Verify infrastructure modules (WiFi, SystemInfo) are present; add any that are missing

    → Full status: [Deploy Summary](status/deploy-summary.md)

These tests are the **guardrails for all future development**. If a change breaks something, the test run flags it immediately — whoever (or whatever) introduced it. The codebase is, by design, hard to break silently.

### Built to work with modern tooling — including AI

projectMM is designed to be read and extended by anyone: a new contributor, an experienced C++ developer, or a coding assistant. The clear module boundaries, the explicit JSON-driven wiring, and the test suite all serve that goal regardless of your tooling preferences.

If you do choose to use an AI coding assistant, the architecture pays off particularly well: modules are self-contained, the test suite gives immediate feedback on any regression, and the deploy pipeline can be driven end-to-end from a single command. An AI agent can propose a change, run the tests, fix what breaks, flash to hardware, and confirm live behaviour — all in one session. That tight loop is what makes fast, confident development possible, with or without human fingers on every keystroke.

Regardless of whether you use AI agents or not, the same clean architecture, the same guardrails, the same result.

### A fully automated device farm

The entire deployment lifecycle — build, flash, filesystem upload, WiFi injection, run check, live test, summary report — is scripted in Python and can be driven by a single command:

```sh
python3 deploy/all.py
```

This makes it practical to maintain a rack of ESP32 boards of different types, all automatically tested on every release. Adding a new board is as simple as plugging in a USB cable and running `deploy/devicelist.py`.

→ Details: [Deploy Guide](developer-guide/deploy.md)

### Runs on PC, not just ESP32

projectMM runs natively on macOS, Linux, and Windows. This has two immediate benefits:

- **Fast iteration.** Develop and test an effect on your laptop, no flashing required.
- **PC as a network node.** Once Art-Net out lands (Release 4), any effect running on PC can drive Art-Net-compatible fixtures — off-the-shelf or other projectMM devices — over the network.

### Everything is a Module

MoonLight distinguished between *Modules* (menu items) and *Nodes* (effects, modifiers, layouts, drivers inside a module). In projectMM everything is a `Module` with the same `setup()` / `loop()` / `teardown()` lifecycle. The runtime does not know about lights — light control is just a set of modules. The same shape works for audio processing, sensor pipelines, or anything else that runs in a loop.

→ [Module overview](user-guide/modules/index.md) · [Add a Module](developer-guide/add-a-module.md)

### A UI that writes itself

The frontend is plain HTML / CSS / JavaScript — no framework, no build step, no Svelte. Every Module describes its controls as JSON, and the frontend renders them automatically. **Adding a new module requires zero frontend code.** Despite its small footprint the UI is fully capable, and the clean module-driven approach means it keeps pace with new modules without any extra effort.

### The real Moon Module

Both of these ideas — everything is a module, and a UI that writes itself — were first realised in **StarLight**. MoonLight made a deliberate trade: adopting SvelteKit brought a much more polished UI and solid stateful services, which was absolutely the right call at the time. In doing so the module concept was adapted into *Modules* and *Nodes*, and the self-describing UI shared space with Svelte's own rendering layer. Those were reasonable choices given the tooling and expertise available then.

MoonLight still improved dramatically compared to what came before — better structure, better tooling, a more powerful effects engine. projectMM takes that maturity and brings the original idea back in its purest form: a single, clean module abstraction with no framework in the way.

Now we finally understand what [MoonModules](https://moonmodules.org) was always pointing at. The `Module` in projectMM is the real Moon Module. 🌙

### Multi-device as a first-class goal

The test infrastructure makes multi-device scenarios easy to validate automatically:

- One device sending Art-Net (or DDP / E1.31), another receiving it — a live test can trigger the send, capture the receive, and verify the result.
- **SuperSync** — a long-promised feature first demoed on WLED-MM: devices discovering each other, one controller distributing an effect across a swarm of nodes. Think drone-swarm light shows, fully scripted and tested.

---

## Where things stand today

| Capability | Status |
|---|---|
| Unit tests | ✅ 205/205 passing |
| PC build + live tests | ✅ |
| ESP32 build + live tests | ✅ (esp32s3_n16r8) |
| Effects (Sine, Ripples, Lines, Brightness modifier) | ✅ |
| Full Python deploy pipeline | ✅ |
| Art-Net out | 🔜 Release 4 Sprint 6 |
| Multi-device discovery | 🔜 Release 4 Sprint 1B |
| PSRAM pixel buffers | 🔜 Release 4 Sprint 2 |

→ Live status: [Deploy Summary](status/deploy-summary.md)  
→ Full roadmap: [Development History](development/index.md)

---

## Want to explore further?

- [Getting Started](user-guide/getting-started.md) — run projectMM on your PC or ESP32 device in minutes
- [Architecture](developer-guide/architecture.md) — how the runtime fits together
- [Add a Module](developer-guide/add-a-module.md) — contribute your own effect or driver
- [GitHub](https://github.com/ewowi/projectMM) — source, issues, and discussions
