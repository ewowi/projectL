# Release 5 — Virtual/Physical Layer Architecture

> **Theme:** Release 5 rebuilds the pixel pipeline around a clean Virtual/Physical layer split inspired by MoonLight. Effects render into a virtual coordinate space; layouts own the mapping to arbitrary physical arrangements (rings, wheels, multi-strip installations). This enables non-rectangular fixtures to preview correctly, supports 1:0 / 1:1 / 1:N pixel mappings, and lays the foundation for virtual-space modifiers (mirror, rotate, …).

---

## Release Overview

### What was delivered in Release 4 — build on this

| Strength | Notes |
|----------|-------|
| PAL v1 | Zero `#ifdef ARDUINO` in modules; all platform calls route through `pal::` |
| PSRAM pixel buffers | Full 16x16+ grids without exhausting internal RAM |
| Dual-core dispatch | Effects on Core 0, drivers on Core 1 via binary semaphore |
| Art-Net in/out | Two-device live test passing; broadcast delivery ratio measured |
| Optional system modules | TasksModule and FileManagerModule loadable at runtime |
| Test classification | smoke / format / behavioral / integration badges in test-results.md |
| Library packaging | ProducerModule, ConsumerModule, CoreRegistrations.cpp, library.json srcFilter (R4S11) |

### What Release 5 addresses

| Problem | Sprint |
|---------|--------|
| Preview system is fragile; snapshot() scan order determines output | Sprint 1 (PreviewModule stopgap — rectangular only) |
| Effects and drivers share one rectangular buffer; no way to express non-rectangular fixtures | Sprint 2 (Virtual/Physical split + PhysMap) |
| Rings, wheels, and 3D fixtures cannot be previewed as their actual shape | Sprint 3 (Non-rectangular layouts + 3D preview) |
| Cannot compose an installation from multiple independent strips under one driver | Sprint 4 (Multi-layout per DriverLayer) |
| No way to mirror, rotate, or otherwise transform virtual output before driving | Sprint 5 (Virtual-space modifiers) |

> OTA, PPA blending, Windows build, ESP32-P4, and table controls — originally planned for Release 5 — are deferred to Release 6. See the "Deferred to Release 6" section below.

---

## Sprints

| Sprint | Goal |
|--------|------|
| [Sprint 1](#sprint-1) | PreviewModule stopgap: dedicated module owns WebSocket pixel preview (rectangular layouts only) |
| [Sprint 2](#sprint-2) | Virtual/Physical layer split + PhysMap (1:0, 1:1, 1:N mappings) |
| [Sprint 3](#sprint-3) | Non-rectangular layouts (RingLayout, WheelLayout) + 3D point-cloud preview |
| [Sprint 4](#sprint-4) | Multi-layout per DriverLayer: one driver covers many strips / an installation |
| [Sprint 5](#sprint-5) | Virtual-space modifiers (mirror, rotate) — first real 1:N use case |

---

## Sprint 1 — PreviewModule {#sprint-1}

> **Scope note:** Sprint 1 is a rectangular-only stopgap that fixes the immediate snapshot-ordering fragility. The fuller virtual/physical redesign — which allows PreviewModule geometry to be derived from `Layout` rather than set by the operator, and supports non-rectangular fixtures — lands in Sprint 2–3.

### Scope

**Goal:** replace the ad-hoc `snapshot()` scanning in `pixelSnapshot()` with a dedicated `PreviewModule` that explicitly owns grid geometry and WebSocket pixel delivery. The current approach — scanning all modules for the first one that returns `true` from `snapshot()` — is fragile: iteration order determines which module wins, library version affects whether `ProducerModule::snapshot()` fires, and every new domain (FastLED-MM, audio, servo) must suppress or implement `snapshot()` manually.

**The right model (Sprint 1 scope):** the operator adds a `PreviewModule` to the pipeline, wires it to a source, and sets its `width`/`height` controls. Everything else is inert. *(Sprint 2 makes the width/height controls redundant by deriving them from the wired `DriverLayer`'s layout.)*

---

**Part A — `PreviewModule` class.**

New module at `src/modules/system/PreviewModule.h`:

| Control | Type | Description |
|---------|------|-------------|
| `width` | `slider` (1-512) | Panel width in pixels |
| `height` | `slider` (1-512) | Panel height in pixels |
| `depth` | `slider` (1-64) | Panel depth (1 for flat panels) |

`setInput("producer", m)` wires to any `ProducerModule`. In `loop()`, the module reads the producer's buffer and caches the packed wire frame (`0x02` format) into a pre-allocated `vector<uint8_t>`. `snapshot()` returns that cache.

No `snapshot()` implementation is needed anywhere else. `DriverLayer`, `ProducerModule`, and `FastLEDDriverModule` all revert to the default `return false`.

---

**Part B — `pixelSnapshot()` targets `PreviewModule` first.**

Change `ModuleManager::pixelSnapshot()` to scan for a `PreviewModule` by type name before falling back to the general scan. If none is wired, fall back silently (no preview). Remove the general scan entirely if the fallback proves unnecessary.

---

**Part C — FastLED-MM integration.**

In `FastLED-MM/src/main.cpp`:

- Remove `snapshot()` override from `FastLEDDriverModule`.
- Add `REGISTER_MODULE(PreviewModule)`.
- In `firstBoot()`, add a `PreviewModule` instance wired to `WaveRainbow2DEffect` with `width=16, height=16`.

The preview renders correctly regardless of which library version of `ProducerModule` is cached.

---

**Part D — Remove `snapshot()` from `ProducerModule` and `DriverLayer`.**

Once `PreviewModule` is the sole snapshot source, remove the `snapshot()` / `snapshotWidth/Height/Depth()` virtual methods from `ProducerModule` and the `snapshot()` override from `DriverLayer`. This simplifies both classes and eliminates the ordering ambiguity.

---

**Definition of Done:**

- `PreviewModule` registered; loadable via REST/UI; `width`, `height`, `depth` controls persist to state
- `pixelSnapshot()` uses the wired `PreviewModule`; no fallback scan needed
- `ProducerModule` has no `snapshot()` virtual methods; `DriverLayer` has no `snapshot()` override
- FastLED-MM `main.cpp` uses `PreviewModule`; no `snapshot()` in effect or driver classes
- WebGL preview renders a 16x16 grid correctly on ESP32-S3-N16R8
- Unit test: `PreviewModule` wired to a stub producer returns a correctly formed `0x02` wire frame

**Complexity estimate: Low-Medium (1-2 days).** `PreviewModule` itself is straightforward; the tricky part is cleanly removing `snapshot()` from `ProducerModule` and `DriverLayer` without breaking the existing projectMM pipeline tests.

### Result

**Status: Complete.** All DoD items met.

| DoD item | Status |
|----------|--------|
| `PreviewModule` registered; loadable via REST/UI; `width`, `height`, `depth`, `logEveryN` controls persist | ✅ |
| `pixelSnapshot()` targets `PreviewModule` by name; no fallback scan | ✅ |
| `ProducerModule` has no `snapshot()` virtual methods; `DriverLayer` has no `snapshot()` override | ✅ |
| FastLED-MM `main.cpp` uses `PreviewModule`; no `snapshot()` in effect or driver classes | ✅ |
| WebGL preview renders a 16x16 grid correctly on ESP32-S3-N16R8 | ✅ (verified via pixelSnapshot live test; visual confirmed by pixel checksum) |
| Unit test: `PreviewModule` wired to a stub producer returns a correctly formed `0x02` wire frame | ✅ 8 new tests in `test_websocket.cpp` |

**Test count:** 261/261 unit tests passing. All 6 live tests passing on PC, MM-70BC (ESP32-S3-N16R8), MM-ESP32 (ESP32dev).

**Wire format:** `[0x02][w_lo][w_hi][h_lo][h_hi][d_lo][d_hi][RGB...]` — 7-byte header (was 5 in the old `DriverLayer::snapshot()` format).

**Key design change from spec:** `PreviewModule` always uses actual source geometry (`sw/sh/sd` from `pixelBuf()`) for the wire frame header, ignoring the `width`/`height`/`depth` control values. This prevents stale persisted state files from silently suppressing the preview. Controls become virtual-grid hints for the frontend renderer — consistent with their Sprint 2 role, where they will be derived from the `Layout` extent rather than set manually.

### Retrospective

**What went well:**
- `pixelBuf()` virtual on `StatefulModule` is a cleaner API than `snapshot()`: returns dimensions alongside the data pointer, eliminating the separate `snapshotWidth/Height/Depth()` accessors.
- Removing the geometry-mismatch validation gate simplified `PreviewModule::loop()` and made the module resilient to state-file drift.
- The test suite caught three distinct bugs: geometry mismatch (6 failures), a SIGSEGV from `CHECK` on an empty buffer after a failed assertion, and missing `pl.publish()` before `cl.loop()` (zero-pixel test).

**What was tricky:**
- State file contamination: `state/consumer1.json` persisting `10x10x10` dimensions overrode `test_modules.json` props (which expected `16x16`), producing a geometry mismatch that showed up only in `ModuleManager`-level tests. Root cause took time to identify from the `tick=0` health report.
- `EffectsLayer::loop()` is intentionally a no-op; `publish()` must be called explicitly after effects write pixels. This is non-obvious and tripped a test that checked for non-zero pixel values.

**Seeds for Sprint 2:**
- `PreviewModule` controls (`width`/`height`/`depth`) are now purely informational. Sprint 2 should derive them from the wired `DriverLayer`'s `Layout::extent()` and hide them from the operator.
- `EffectsLayer` still owns its own buffer dimensions; Sprint 2 Part D makes it read them from its `DriverLayer` input instead.
- `PhysMap` design is fully documented in this file and ready to implement.

---

## Sprint 2 — Virtual/Physical Layer Split + PhysMap {#sprint-2}

### Scope

**Goal:** decouple *where* effects render (the virtual coordinate space) from *where* pixels are physically driven (the LED arrangement). This is the foundation that makes Sprints 3–5 possible.

**Why now:** today `EffectsLayer` and `DriverLayer` each own an identically-sized rectangular RGB buffer, and `Layout` only declares the extent of that shared geometry. To support rings, wheels, or installations of multiple strips under one logical driver, the driver needs its own **physical** space whose mapping to/from the **virtual** space is owned by the layout. Sprint 1 fixed the preview symptom; this sprint fixes the root cause.

Architecture inspired by [MoonLight's virtual/physical layers](https://moonmodules.org/MoonLight/develop/layers) and its `PhysMap` primitive, adapted to projectMM's module system.

---

#### Part A — `PhysMap` data structure

`src/core/PhysMap.h` — the single mapping primitive between virtual and physical coordinates.

```cpp
class PhysMap {
public:
    // Index width picked at allocation time based on pal::total_psram_kb():
    //   no  PSRAM → uint16_t (caps virtual grid at ~65k pixels; 256×256 or 40×40×40)
    //   has PSRAM → uint32_t (4B virtual pixels; suitable for large installations)
    // Follows MoonLight's convention.

    static constexpr uint32_t NO_VIRT = 0xFFFFFFFFu;  // sentinel for 1:0 mapping

    void     resize(size_t physCount);         // allocate; layout-change path only
    void     set(size_t p, uint32_t virtIdx);  // map[p] = v, or NO_VIRT
    uint32_t at(size_t p) const;               // hot path read (inlined)
    size_t   physCount() const;
};
```

Supported mappings, each handled by the same flat table:

| Case | How it looks in the table |
|------|---------------------------|
| **1:0** (virtual has no physical) | `map[p] == NO_VIRT` → physical stays black |
| **1:1 identity** | `map[p] == p` |
| **1:1 shuffled** (serpentine, reverse) | `map[p] == permuted index` |
| **1:N** (one virtual drives N physical; e.g. mirror modifier) | same `virtIdx` appears in multiple `map[p]` slots — free, no extra storage |

**Memory:** 2 or 4 bytes per physical LED. 5 000 LEDs without PSRAM = 10 KB. Rebuild happens only on layout change, never per frame.

**Why flat table and not `forEachLightIndex`-style callback:**
- O(1) hot-path lookup, cache-friendly (16 entries / cache line at `uint16_t`).
- Zero virtual-dispatch per LED.
- Layouts with a too-large synthetic-coordinate space can override `buildPhysMap()` with RLE or on-demand computation; the hot path is still flat reads.

---

#### Part B — `Layout` builds the `PhysMap`

Extend `src/modules/layouts/Layout.h`:

```cpp
class Layout : public StatefulModule {
public:
    virtual void extent(uint16_t& w, uint16_t& h, uint16_t& d) const = 0;

    // NEW: populate the physical→virtual index table. Called by DriverLayer
    // in onChildrenReady() (layout-change path, never hot path).
    virtual void buildPhysMap(PhysMap& out) const = 0;
};
```

`GridLayout::buildPhysMap()` reuses the existing `buildMappings_()` logic and produces:
- identity when `serpentine_ == false`,
- row-reversing on odd rows when `serpentine_ == true`.

No ring / wheel layouts yet — those are Sprint 3.

---

#### Part C — `DriverLayer` owns the physical buffer, projects via `PhysMap`

`DriverLayer` becomes the Physical Layer:

- Holds a `physical_` `RGB*` buffer sized by `layout.extent()` × 1 virtual source (or union of sources).
- In `onChildrenReady()`: calls `layout->buildPhysMap(physMap_)` once.
- In `loop()`, hot path becomes:

```cpp
// blend all virtual sources into virtualBlend_ (existing additive-blend logic)
// then project virtual → physical through PhysMap
for (uint32_t p = 0; p < physMap_.physCount(); ++p) {
    uint32_t v = physMap_.at(p);
    physical_[p] = (v == PhysMap::NO_VIRT) ? RGB{0,0,0} : virtualBlend_[v];
}
```

In Sprint 2 the virtual and physical extents still coincide (GridLayout is rectangular). Sprint 4 generalises this when union of layouts expands the virtual canvas beyond any single physical sub-region.

---

#### Part D — `EffectsLayer` reads dims from its `DriverLayer`

New wiring — not parent/child, just a reference (per user decision):

```cpp
// In state/modulemanager.json:
{ "id": "effects1", "type": "EffectsLayer",
  "inputs": { "driver": "driver1" } }
```

On `setInput("driver", m)`: `EffectsLayer` remembers its reference and, during `setup()` (or on `onInputExtentChanged()` — a new hook on `DriverLayer` that fires after `buildPhysMap()`), sizes its own buffer from `driver.extent()`. `EffectsLayer` loses its own `width` / `height` / `depth` props.

Existing effect modules (`SineEffect`, `RipplesEffect`, …) keep writing into the rectangular virtual buffer. Their rendering code does not change.

---

#### Part E — `PreviewModule` wires to the virtual side by default

Sprint 1 leaves `PreviewModule` accepting any `StatefulModule` as `source`. In Sprint 2 the recommended wiring is `preview.source = effectsLayer` so operators preview *what effects render* independent of physical mapping. Previewing the physical side (post-`PhysMap`) becomes Sprint 3's concern when the wire format gains coordinates.

---

**Definition of Done:**

- `PhysMap` class with unit tests for 1:0, 1:1 identity, 1:1 shuffled, 1:N
- Index-width selection (uint16_t vs uint32_t) driven by `pal::total_psram_kb() > 0` at allocation time; unit test forces both paths
- `Layout::buildPhysMap()` virtual added; `GridLayout` implements identity and serpentine
- `EffectsLayer` loses `width` / `height` / `depth` props; sizes from `setInput("driver", …)`
- `DriverLayer` projects virtual → physical through `PhysMap` in `loop()`; output is byte-identical to R4 baseline for an identity mapping (existing pipeline tests stay green)
- Frame time on esp32s3_n16r8 at 16×16×1 within 5 % of R4 baseline; measurement published in Result
- All Sprint 1 tests still green

**Complexity estimate: High (4–6 days).** Touches the hot path; requires careful regression testing.

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 3 — Non-Rectangular Layouts + 3D Preview {#sprint-3}

### Scope

**Goal:** with the virtual/physical split in place, add layouts for fixtures that are not a rectangle — most notably a 241-LED ring and a radial wheel — and extend the previewer to render them as their actual shape rather than a masked rectangle.

**Concrete layouts in this sprint:**

- **`RingLayout`** — N LEDs arranged on a circle (N configurable; 241 is the MoonLight reference). See the MoonLight [ring layout](https://github.com/MoonModules/MoonLight/blob/9a8b914eab3ce3007ca04acbd97402629d5c9ccc/src/MoonLight/Nodes/Layouts/L_MoonLight.h#L480-L574).
- **`WheelLayout`** — spokes radiating from a centre. See the MoonLight [wheel layout](https://github.com/MoonModules/MoonLight/blob/9a8b914eab3ce3007ca04acbd97402629d5c9ccc/src/MoonLight/Nodes/Layouts/L_MoonLight.h#L798-L831).

Each provides both a `PhysMap` (for the hot path) **and** a per-LED `(x, y, z)` coordinate list (for the previewer). Coordinates are computed in `setup()` and whenever relevant controls change — never on the hot path.

---

#### Part A — `Layout::physicalCoords()` virtual

Extend `Layout`:

```cpp
// Per-physical-LED 3D position in the virtual extent. In the same coordinate
// system used by PhysMap (i.e. inside the extent() box), with floating-point
// positions so off-grid fixtures (rings, spirals) render accurately.
struct PhysCoord { float x, y, z; };

virtual const PhysCoord* physicalCoords() const = 0;
virtual size_t           physicalCoordCount() const = 0;
```

`GridLayout` implements this trivially (`x = i % w`, `y = (i / w) % h`, etc.). Ring / wheel compute once at setup, cache in a small array. Memory is `12 × physCount` bytes (3 floats per LED).

---

#### Part B — New preview wire format (`0x03`)

Current `0x02` header is rectangular-only. Add a coord-per-LED frame:

```
[0x03]              1 byte
[count lo hi]       2 bytes (physical LED count)
[x0 y0 z0]          12 bytes (3 × float32)
[r0 g0 b0]          3 bytes
…                   per-LED
```

`PreviewModule` emits `0x03` when its source layout provides `physicalCoords()`, `0x02` otherwise. Frontend `PreviewWidget` branches on the first byte.

---

#### Part C — Frontend point-cloud renderer

Add a WebGL / Three.js-ish renderer that plots N coloured points at `(x, y, z)`. Camera: orbit + zoom. Starts top-down (z-axis toward viewer). Graceful fallback: if WebGL unavailable or coord count too high, fall back to the existing rectangular canvas with masked pixels.

---

**Definition of Done:**

- `RingLayout` renders 241 LEDs; physical coords form a circle; `buildPhysMap` identity by default, reverse by toggle
- `WheelLayout` with N spokes × M LEDs per spoke; coords form radial lines
- `PreviewModule` emits `0x03` frames when source has `physicalCoords`; rectangular sources still get `0x02`
- Frontend renders ring fixture recognisably as a circle at 30 FPS+
- Unit tests: per-layout, check that coord count matches PhysMap physCount; check a few landmark coords (first, middle, last)

**Complexity: Medium-High (3-5 days).** Backend layout math + frontend 3D renderer.

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 4 — Multi-Layout per DriverLayer {#sprint-4}

### Scope

**Goal:** let a single `DriverLayer` host multiple `Layout` children that together form one installation — e.g. three independent LED strips wired to the same microcontroller, or a ring + a grid behind it. Each layout contributes its own PhysMap segment; the virtual canvas becomes the union bounding box of all layouts.

**Use cases:**
- Multi-strip art installations where individual strips map into one conceptual virtual space.
- Mixed fixture types under a single driver (a ring *plus* a grid).
- Future: parts of one installation sent to GPIO, parts to Art-Net — a separate driver per output but layouts can be offset-positioned consistently in the shared virtual space.

---

#### Part A — Layout offset and aggregated extent

Add offset controls to `Layout`:

```cpp
// Position of this layout's (0,0,0) corner inside its parent DriverLayer's
// virtual canvas. Defaults to (0,0,0) for backwards compatibility.
float offsetX_ = 0, offsetY_ = 0, offsetZ_ = 0;
```

`DriverLayer::onChildrenReady()` recomputes its extent as the union bounding box of every child layout (`offset + extent`), then concatenates each child's PhysMap into its own `physMap_` in order — physical indices are layout-0-first, then layout-1, etc.

---

#### Part B — Composed `PhysMap`

```
physical[0..n0)        ← layout 0 pixels at coordinates (layout0.offset + layout0.localCoord)
physical[n0..n0+n1)    ← layout 1 pixels
…
```

Each layout's `buildPhysMap` still returns indices into the *virtual* canvas. The driver adjusts by the layout's offset when computing virtual indices before storing. Aggregation is O(sum of physCounts) and runs once per layout-change.

---

#### Part C — Preview of aggregated fixture

`PreviewModule` in `0x03` mode emits all physical coords across all layouts in one frame; the frontend point-cloud renders them together. A single installation shows as its actual combined shape.

---

**Definition of Done:**

- `DriverLayer` supports N ≥ 2 `Layout` children; extent = union bounding box
- Aggregated PhysMap correctly routes virtual pixels to each layout's physical strip
- Unit test: two offset GridLayouts produce a composite map that preserves each sub-region's pixel values
- Preview shows combined fixture (tested with ring + grid)
- All Sprint 2/3 tests stay green

**Complexity: Medium (3-4 days).**

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 5 — Virtual-Space Modifiers {#sprint-5}

### Scope

**Goal:** introduce modifier modules that transform the virtual layer before it is projected through `PhysMap`. First modifier: **mirror** — demonstrates the 1:N mapping end-to-end. Second: **rotate** by multiples of 90° (trivial coord transform).

**Design.** Modifiers sit between the effects' virtual output and the driver's `PhysMap` projection. They can either:
- **Rewrite the virtual buffer** (CPU pass; straightforward) — default for prototypes.
- **Rewrite the driver's `PhysMap`** so the hot path stays a single pass — preferred for modifiers expressible as index permutation (mirror, rotate, offset, tile). The modifier registers in `onChildrenReady()` and transforms the `PhysMap` in place; no per-frame cost beyond the existing projection.

Mirror is the canonical 1:N example: physical LEDs on both halves of the fixture point to the same virtual index.

---

#### Part A — `ModifierModule` base class

`src/modules/modifiers/ModifierModule.h` — parent/child of a `DriverLayer`; called at the end of `onChildrenReady()` with a reference to the driver's `PhysMap` so it can transform it. Chained by insertion order under the driver.

```cpp
class ModifierModule : public StatefulModule {
public:
    const char* category() const override { return "modifier"; }
    virtual void applyToPhysMap(PhysMap& inout, const Layout& layout) = 0;
};
```

---

#### Part B — `MirrorModifier`

Controls: `axis` (`x` / `y` / `xy`). Rewrites `PhysMap` so that for each physical LED `p`, its virtual index becomes the mirrored-across-axis value. Physical LEDs on opposite sides of the mirror axis now share a virtual source — the 1:N case.

---

#### Part C — `RotateModifier`

Controls: `rotation` (`0` / `90` / `180` / `270`). Permutes virtual indices in the PhysMap. 0°/180° are trivial; 90°/270° require the driver's virtual extent to be square (validated at setup time).

---

**Definition of Done:**

- `ModifierModule` base class added; DriverLayer consults each child modifier after building its PhysMap
- `MirrorModifier` works end-to-end: set up a 16×16 grid, apply `axis=x`, verify each virtual pixel appears at both `(x, y)` and `(w-1-x, y)` in the physical output
- `RotateModifier` works for 0/90/180/270 on a square grid; errors cleanly on non-square
- 1:N mapping verified in unit test: after `MirrorModifier`, at least one virtual index appears at ≥ 2 physical positions in PhysMap
- All Sprint 2-4 tests stay green

**Complexity: Medium (2-3 days).**

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Deferred to Release 6

These sprints were originally scoped for Release 5 but deferred so Release 5 can focus on the virtual/physical pipeline. Full scope text is preserved in git history of this file (see commit moving them out) and summarised here:

| Deferred Sprint | One-line scope | Prereqs still valid? |
|-----------------|----------------|-----------------------|
| **OTA / FirmwareUpdateModule** | `pal::ota_*` + `POST /api/firmware` + `FirmwareUpdateModule` + frontend file picker. Hardware-in-the-loop verification required. | Yes — independent of virtual/physical work. |
| **ESP32-P4 target + rough ideas** | Add `[env:esp32p4]`, P4 CI job, evaluate per-sprint progress indicator and per-module WebGL window ideas. | Yes. |
| **PPA accelerated blending** | Use ESP32-S3/P4 Pixel Processing Accelerator for `DriverLayer` blend. Register PPA handles once at boot. | Partly — the blend step moves inside the new Virtual/Physical pipeline; PPA will accelerate the virtual-composite loop rather than the per-PhysMap projection. |
| **Windows build + CI + release binary** | `#ifdef _WIN32` in WsServer.h and Pal.h; `ws2_32` link; CI job; `.zip` release artifact. | Yes — independent. |
| **Table control type** | `"table"` control in frontend + `addControl(char*, size_t, …, "table")` in StatefulModule; migrate TasksModule, FileManagerModule, DeviceDiscoveryModule. | Yes — independent. |

## Release 5 Backlog

- **3D previewer camera presets.** Sprint 3 delivers orbit + zoom; presets per fixture type (top-down for rings, side-on for matrix walls) would be a nice-to-have. Pick up after Sprint 3 if user feedback demands it.
- **Per-module WebGL preview pane.** Miniature canvas per module card. Deferred from old Sprint 3; revisit alongside the frontend work in Sprint 3 of this plan.
- **Modifier: palette remapping.** Map virtual RGB through a palette LUT before driving physical pixels. Natural companion to Sprint 5 modifiers; backlogged to keep Sprint 5 small.
- **Non-rectangular modifiers.** `FoldModifier`, `TileModifier`, arbitrary permutation via LUT — pick up once MirrorModifier lands and we see which patterns recur.
- **Performance telemetry for PhysMap projection.** Once PPA enters the picture (Release 6), measure the projection loop's share of frame time and decide whether to accelerate it too.
- **FastLED-MM worked example.** Full step-by-step walkthrough in `library.md` showing how to build a FastLED consumer from scratch. Pick up when a second library consumer exists to generalise from.
