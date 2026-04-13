# projectMM — Implementation

> This document covers how we *build, test, ship, and run* projectMM. Architectural structure is in [architecture.md](architecture.md); design rationale is in [design.md](design.md).

---

## Build and Cross-compilation

projectMM targets three platforms as peers: PC (Linux/macOS/Windows), Raspberry Pi, and ESP32 (classic, S3, P4).

**Strategy (provisional):**

- A single source tree with platform-specific modules and a shared core.
- Native builds on PC and rPi via CMake (or similar).
- ESP32 builds via either ESP-IDF or PlatformIO — see the open decision below.
- The core runtime compiles and runs on PC without hardware present, so most development and debugging happens on PC.

**Iteration 1 targets PC first.** ESP32 is brought online in iteration 2. PC builds eliminate the flash/reflash cycle and maximize iteration speed during early architecture work.

---

## ESP-IDF vs Arduino Framework

**Status:** open.

**Trade-offs:**

| Factor | ESP-IDF only | Arduino-on-ESP-IDF |
|---|---|---|
| Control | Full access to ESP-IDF features (RTOS, drivers, PSRAM layout) | Limited by Arduino abstractions |
| Library compatibility | Some key libraries (e.g. FastLED) are Arduino-oriented | FastLED and most of the ecosystem work out of the box |
| Build complexity | Higher | Lower |
| Footprint | Smaller baseline | Larger baseline |
| Learning curve | Steeper for new contributors | Familiar to most MCU developers |

**Direction:** favor ESP-IDF, particularly for newer boards (ESP32-P4) where ESP-IDF exposes hardware capabilities not available through the Arduino layer. The key enabler is a **platform abstraction layer** that mediates between Arduino-style calls and ESP-IDF calls on ESP32, and between ESP32, rPi, and PC on the other axis. This keeps Modules portable and lets the underlying framework change without rewriting Module code.

**Criterion:** the decision rests primarily on whether the light driver story works without the Arduino framework. FastLED compatibility is the single biggest question. If we can drive lights cleanly from ESP-IDF (either via a FastLED port, a different library, or our own driver), we prefer ESP-IDF only for footprint and control. Otherwise we accept the Arduino layer.

**Action for a later cycle:** prototype the minimum viable light output driver under pure ESP-IDF and measure.

---

## Candidate Third-party Libraries

Libraries currently in use across MoonLight that we may adopt, replace, or drop:

| Library | Used for | Notes |
|---|---|---|
| [FastLED](https://github.com/FastLED/FastLED) | LED / light driving | Arduino-oriented; see ESP-IDF question above |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) | JSON parsing and serialization | Works across Arduino and ESP-IDF; low footprint |
| [ESPAsyncWebServer](https://github.com/me-no-dev/ESPAsyncWebServer) | HTTP/WebSocket server on ESP32 | Well-known but has a history of fragility; alternatives worth evaluating |

**Principle:** any library that pulls a large flash or heap cost must earn its place by measurement, not by familiarity.

---

## Testing

### Levels

1. **Unit tests** — pure logic, run on PC natively. No hardware, no network, no filesystem unless the test provides them.
2. **Integration tests** — multiple Modules, the scheduler, the hot path. Run on PC.
3. **Platform tests** — build and smoke-test on each target platform.
4. **Hardware-in-the-loop** — deploy to a real ESP32/rPi and observe behavior.

### Tooling to Evaluate

- **[Wokwi](https://wokwi.com/)** — browser-based ESP32 simulator. Potentially valuable for CI because it runs without physical hardware. Needs investigation: does it simulate enough of the peripherals we care about (RMT for LED driving, WiFi, PSRAM)?
- **WASM build of the core** — compile the platform-abstract core to WASM and run it in CI or in-browser. Gives us ESP32-like timing pressure with better instrumentation. Exploratory.
- **Native test on PC** — the default and the fastest. Every Module should have a PC-native test.
- **Hardware farm** — longer term: a small rack of ESP32 and rPi devices that CI can deploy to and observe (e.g. via a camera pointed at an LED strip, or by reading back state over MQTT).

### Open questions

- Can we automate "the output looks right" for LED output, or does that always need a human eye?
- Does Wokwi cover RMT-based LED output well enough to be part of CI?

---

## CI / CD

**Goals:**

- Every PR builds for PC, rPi, and at least one ESP32 variant.
- Every PR runs native tests on PC.
- Simulator-based tests (Wokwi or WASM) run where practical.
- Releases produce installable artifacts for each platform.
- Hardware-in-the-loop runs on a schedule or on opt-in PRs, not every push.

**Platform:** GitHub Actions initially. The repository already lives on GitHub.

---

## Installer / Updater

**Goal:** a user can install projectMM on their target (PC or MCU) without reading a build guide, and upgrade in place.

- **ESP32:** web-based flasher (similar to [ESP Web Tools](https://esphome.github.io/esp-web-tools/)) and OTA updates from a running instance.
- **Raspberry Pi:** a prebuilt package or an install script.
- **PC:** a standalone binary per OS, optionally bundled with the frontend.

Details deferred to a later cycle. Tracked in the [Parking Lot](iterations.md#parking-lot).

---

## Documentation

**Tool:** MkDocs (provisional), aligned with current MoonModules practice.

**Principles:**

- Documentation lives in the repository next to the code it describes.
- Every Module ships with a short doc page that is partly auto-generated from its JSON UI description.
- Architecture, design, and implementation documents (this one, and its siblings) are the entry points for contributors.
- "Read the code to understand the system" is a failure mode, not a plan.

---

## Open Implementation Questions

- **ESP-IDF vs Arduino** — see above.
- **Light output driver under ESP-IDF** — feasibility of FastLED alternative or port.
- **Simulator coverage** — how far can Wokwi/WASM take us?
- **Hardware-in-the-loop** — what does an affordable, reliable setup look like?
- **Installer strategy per platform** — deferred.
- **Release cadence and versioning** — not yet decided.
