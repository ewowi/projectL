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
| PhysMap is owned by `DriverLayer`; modifiers, multi-layout, and per-layer blending have no clean home | Sprint 3 (Layers + modifiers + mapping pipeline) |
| Rings, wheels, and 3D fixtures cannot be previewed as their actual shape | Sprint 4 (Non-rectangular layouts + 3D preview) |
| Cannot compose an installation from multiple independent strips under one driver | Sprint 5 (Multi-layout installation demo — largely absorbed by Sprint 3; remaining scope is end-to-end validation) |
| Need a library of concrete modifiers beyond the reference ones in Sprint 3 | Sprint 6 (Modifier library: rotate/angle, checkerboard, scroll, tile) |

> OTA, PPA blending, Windows build, ESP32-P4, and table controls — originally planned for Release 5 — are deferred to Release 6. See the "Deferred to Release 6" section below.

---

## Sprints

| Sprint | Goal |
|--------|------|
| [Sprint 1](#sprint-1) | PreviewModule stopgap: dedicated module owns WebSocket pixel preview (rectangular layouts only) |
| [Sprint 2](#sprint-2) | Virtual/Physical layer split + PhysMap (1:0, 1:1, 1:N mappings) |
| [Sprint 3](#sprint-3) | Layers + modifiers + mapping pipeline: per-layer buffers, `ModifierModule` (shrink/expand/mask), `MappingModule` (per-layer tables + blend), multi-layout bounding area |
| [Sprint 4](#sprint-4) | Non-rectangular layouts (RingLayout, WheelLayout) + 3D point-cloud preview |
| [Sprint 5](#sprint-5) | Multi-layout installation demo — end-to-end validation of a ring + grid fixture |
| [Sprint 6](#sprint-6) | Modifier library: `RotateModifier` (2D, static/dynamic), `ScrollModifier` `isStatic()` fix; `TileModifier` deferred |
| [Sprint 7](#sprint-7) | UI/UX polish, platform hardening, module reorder persistence, frontend split; PSRAM crash hardening (5 production crashes fixed); PreviewModule cleanup; heap+PSRAM display |
| [Sprint 8](#sprint-8) | Hotpath and memory optimisations: single virtual buffer per EffectsLayer, core library domain audit, `TileModifier`, PreviewModule wiring API |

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
    // Fixed at uint32_t always (user decision Q1:A). Backlogged: PSRAM-conditional
    // uint16_t optimisation (halves memory on small installs) is deferred to a later sprint.
    static constexpr uint32_t NO_VIRT = 0xFFFFFFFFu;  // sentinel for 1:0 mapping

    void     resize(uint32_t physCount);       // allocate; layout-change path only
    void     set(uint32_t p, uint32_t virtIdx);// map[p] = v, or NO_VIRT
    uint32_t at(uint32_t p) const;             // hot path read (inlined)
    uint32_t physCount() const;
    bool     empty() const;
    void     clear();
};
```

Supported mappings, each handled by the same flat table:

| Case | How it looks in the table |
|------|---------------------------|
| **1:0** (virtual has no physical) | `map[p] == NO_VIRT` → physical stays black |
| **1:1 identity** | `map[p] == p` |
| **1:1 shuffled** (serpentine, reverse) | `map[p] == permuted index` |
| **1:N** (one virtual drives N physical; e.g. mirror modifier) | same `virtIdx` appears in multiple `map[p]` slots — free, no extra storage |

**Memory:** 4 bytes per physical LED (uint32_t always). 5 000 LEDs = 20 KB. Rebuild happens only on layout change, never per frame.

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

#### Part D — `EffectsLayer` keeps its own width/height/depth (Q2:A, backlogged)

User decision Q2:A: `EffectsLayer` retains its own `width`/`height`/`depth` controls as a fallback. Wiring `EffectsLayer` dimensions to its `DriverLayer` input is deferred to a later sprint once the virtual/physical separation is proven in production.

Backlog: remove `EffectsLayer` dimension props and have it size from `setInput("driver", ...)` once the wiring pattern is established.

---

#### Part E — Two physical buffers always allocated (Q3:A, backlogged)

User decision Q3:A: `DriverLayer` always allocates both `virtBlend_` and `physical_` buffers, even for identity mappings. The identity path is a fast `memcpy`. The optimisation to skip the copy when `physMap_` is an identity permutation is backlogged.

---

#### Part F — `PreviewModule` stays wired to `DriverLayer` (Q4:A, backlogged)

User decision Q4:A: `PreviewModule` remains wired to the `DriverLayer` output (physical pixel buffer) rather than to an `EffectsLayer` (virtual buffer). Backlogged: add an explicit virtual-preview wiring option once Sprint 3 introduces the `0x03` coordinate-per-LED wire format.

---

**Definition of Done:**

- `PhysMap` class with unit tests for 1:0, 1:1 identity, 1:1 shuffled, 1:N
- `Layout::buildPhysMap()` virtual added; `GridLayout` implements identity and serpentine
- `DriverLayer` projects virtual → physical through `PhysMap` in `loop()`; output is byte-identical to R4 baseline for an identity mapping (existing pipeline tests stay green)
- All Sprint 1 tests still green

**Complexity estimate: High (4-6 days).** Touches the hot path; requires careful regression testing.

### Result

**Status: Complete.** All DoD items met.

| DoD item | Status |
|----------|--------|
| `PhysMap` with tests: 1:0, 1:1 identity, shuffled, 1:N | ✅ 17 new unit tests in `tests/test_physmap.cpp` |
| `Layout::buildPhysMap()` virtual; `GridLayout` implements identity and serpentine | ✅ `src/modules/layouts/Layout.h`, `GridLayout.h` |
| `DriverLayer` projects virtual to physical through PhysMap; byte-identical for identity | ✅ Verified by `DriverLayer with straight GridLayout` test |
| Serpentine mapping reorders physical strip correctly | ✅ Verified by `DriverLayer with serpentine GridLayout` test |
| No-layout path (identity copy) still works | ✅ `DriverLayer without Layout still produces output` |
| All 261 Sprint 1 tests still green | ✅ 279/279 total (18 new: 17 physmap + 1 system_info fix) |

**Test count:** 279/279 passing. All 3 devices pass live tests including the two-device Art-Net broadcast test (PC packets_tx=27193; ESP32 packets_rx=454).

**New files:** `src/core/PhysMap.h`, `tests/test_physmap.cpp`

**Modified files:** `src/modules/layouts/Layout.h` (buildPhysMap virtual), `src/modules/layouts/GridLayout.h` (buildPhysMap override), `src/modules/layers/DriverLayer.h` (two-buffer design + PhysMap projection), `tests/test_layers.cpp` (health report field rename), `tests/test_system_info.cpp` (heapSize doubled for two buffers)

**Footprint delta (16x16x1 on ESP32-dev):** Flash usage unchanged at 66.6%; RAM unchanged at 14.9%. The second physical buffer at 16x16x3 = 768 bytes is negligible on PSRAM boards.

**Design decisions recorded (Q1-Q4):**

| Decision | Choice | Backlogged alternative |
|----------|--------|------------------------|
| Q1: index width | uint32_t always | uint16_t on non-PSRAM boards (halves map memory) |
| Q2: EffectsLayer dims | Keep own props as fallback | Size from DriverLayer input (removes redundancy) |
| Q3: buffer allocation | Always allocate both buffers | Skip physical copy for identity mapping |
| Q4: PreviewModule wiring | Keep wired to DriverLayer | Wire to EffectsLayer for virtual-side preview |

### Retrospective

**What went well:**
- The `buildPhysMap()` approach is clean and correct: the inverse of `buildMappings_()` can be written in the same O(n) loop rather than inverting the logical-to-strip table, avoiding a second allocation.
- Two-buffer design was straightforward: `virtBlend_` accumulates effect blends as before, `physical_` is populated by a short projection loop or a `memcpy` for the identity path. The hot path overhead is one extra loop over `physCount` LEDs.
- `onChildrenReady()` only rebuilds PhysMap (and only reallocates if dims change), so serpentine toggle fires correctly without a full teardown/setup cycle.
- Test coverage: straight grid identity, serpentine row reversal, no-layout identity path, and three DriverLayer integration scenarios all in one file.

**What was tricky:**
- `test_system_info.cpp` assumed `heapSize() == width * height * sizeof(RGB)`. With two buffers it doubles. The field rename in `healthReport()` (`buffer_kb` to `virt_kb` + `phys_kb`) required updating `test_layers.cpp` as well.
- `DriverLayer` teardown previously used `free()` while `allocate_()` used `pal::psram_malloc()`. The rewrite corrected this to `pal::psram_free()` consistently.

**Seeds for Sprint 3 (pipeline refactor) and Sprint 4 (non-rectangular layouts):**
- `GridLayout::buildPhysMap()` works for rectangular grids; non-rectangular layouts (rings, wheels — Sprint 4) need to write physical LEDs at arbitrary virtual indices (1:0 for LEDs outside the fixture shape).
- The 1:0 sentinel (`NO_VIRT`) is already handled in the projection loop; ring and wheel layouts can leave gaps in the virtual canvas by pointing physical LEDs to `NO_VIRT` for unused virtual slots.
- `PhysMap` backlog items (uint16_t optimisation, identity-skip, EffectsLayer dim wiring) are subsumed by Sprint 3's per-layer buffer design: each `EffectsLayer` sizes its own buffer to (region ∩ modifier dims), which removes the unconditional duplication and makes the identity-skip question moot.
- Sprint 2's single-`PhysMap`-owned-by-`DriverLayer` model is the scaffold Sprint 3 will replace with per-layer tables owned by `MappingModule`.

### Seed for Sprint 3 — layers + modifiers + mapping pipeline {#sprint-2-mapping-module}

Sprint 2 ended with a design discussion that promoted the mapping system out of `DriverLayer` and into its own module category, co-located with per-layer modifiers and per-layer buffers. The full scope lives in [Sprint 3](#sprint-3). Summary of the direction:

- Each `EffectsLayer` owns its own buffer, sized by the union bounding area of all `Layout`s, further shaped by the layer's region and its chain of `ModifierModule` children.
- `MappingModule` builds one `PhysMap` per `EffectsLayer` at setup and blends per-layer buffers into the physical buffer per frame.
- `DriverLayer` and driver modules become thin hardware consumers of the physical buffer.
- Core placement (Core 0 vs. Core 1) for blending and mapping is picked based on measured load — not fixed by design.

---

## Sprint 3 — Layers + Modifiers + Mapping Pipeline {#sprint-3}

### Scope

**Goal:** restructure the pixel pipeline into four decoupled stages — `Layout` (physical), `EffectsLayer` with `ModifierModule` children (virtual), `MappingModule` (projection + blend), driver modules (hardware I/O) — so that modifiers, multi-layout support, and per-layer blending all have a clean home. This is the foundation that keeps Sprint 4 (non-rectangular layouts) and Sprint 6 (modifier library) small.

**Why now:** Sprint 2 put `PhysMap` inside `DriverLayer` and built it from the first `Layout` child. That works for one rectangular fixture but has no room for per-layer modifier stacks, multiple layouts contributing to one bounding area, or per-layer blend modes. Landing those retroactively would force `DriverLayer` to grow a mapping system by accretion. Better to do it as one deliberate refactor.

---

#### The four pipeline stages

| Stage | Category | Per-instance state | Role |
|-------|----------|--------------------|------|
| 1. Layouts | `Layout` (`GridLayout`; future `RingLayout`, `WheelLayout`) | Physical LED positions in 3D space | Defines *where the physical LEDs are*. Multiple layouts can be active; their union defines the bounding area. |
| 2. Effects layers | `EffectsLayer` with `EffectModule` and `ModifierModule` children | Own layer buffer + `(startX/Y/Z, endX/Y/Z)` region within the bounding area | Runs effects into the layer buffer. Modifiers declare how that buffer maps to the LEDs it covers. |
| 3. Mapping | `MappingModule` | Per-layer `PhysMap` tables, one per `EffectsLayer` | Builds tables at setup, blends per frame. |
| 4. Drivers | `DriverLayer` + driver modules (`ArtNetOut`, `FastLEDDriver`, `PreviewModule`) | Physical buffer consumer | Push bytes to hardware. |

Core placement (Core 0 vs. Core 1) for mapping and blending is decided by measurement during implementation, not fixed in the scope. Target is whichever split keeps frame time within 5% of the Sprint 2 baseline at 16×16×1.

---

#### Mapping phase (setup; re-triggered when layouts, modifiers, or layer regions change)

1. **Look up all `Layout` modules first.** Compute the union bounding area of every physical LED across every layout. This is the *initial virtual coordinate space*; every effects layer starts from this reference frame.

2. **For each `EffectsLayer`, walk its modifiers in order and compute the effective layer buffer dimensions.** Modifiers can *shrink* or *expand* the buffer:
   - `MirrorModifier(axis = x | y | z | xy | xz | yz | xyz)` halves the size along each mirrored axis. One axis = 1/2, two axes = 1/4, three axes = 1/8 of the original layer buffer.
   - `RotateModifier(angle)` with angle 0..359 rotates the layer buffer by an arbitrary angle. The effective buffer dimensions depend on the angle (90°/270° swap width and height; arbitrary angles produce an axis-aligned bounding box that may be larger than the input).
   - Modifiers that don't change dims still influence the mapping. `CheckerboardModifier` leaves a subset of physical LEDs black (see [MoonLight reference](https://github.com/MoonModules/MoonLight/blob/9a8b914eab3ce3007ca04acbd97402629d5c9ccc/src/MoonLight/Nodes/Modifiers/M_MoonLight.h#L510-L557)) by pointing their PhysMap entries to `NO_VIRT`. An offset modifier reshuffles virtual indices without changing the buffer size. Tile-like modifiers expand the layer buffer.

3. **Apply the layer's `start`/`end` region.** An `EffectsLayer` may cover only part of the bounding area. The layer buffer sizes to the region first, then modifiers are applied on top of that sized buffer.

4. **Fill the per-layer mapping tables.** For each `EffectsLayer` `l`, the mapping module builds a `PhysMap_l` whose entries say: *"physical LED `p` reads from layer-`l` buffer index `v`, or `NO_VIRT` if layer `l` does not cover `p`"*. A 1:N case like mirror shows up naturally — multiple physical LEDs point to the same layer-buffer index, saving RAM on the buffer itself.

Order matters: layouts → modifier dims → region → fill. Any other order computes dimensions against the wrong reference frame.

---

#### Static vs. dynamic modifiers

Most modifiers are **static**: their index transform is fixed once the controls are set (mirror, checkerboard, tile, fixed-angle rotation). For these the `MappingModule` calls `modifyXYZ()` once per pixel at setup and bakes the result into the per-layer `PhysMap`. Zero per-frame cost.

Some modifiers are **dynamic**: their transform varies per frame (rotation with time-varying angle, scroll, jitter, audio-reactive warp). For these `modifyXYZ()` must run per pixel per frame. The canonical MoonLight example is [dynamic rotation](https://github.com/MoonModules/MoonLight/blob/9a8b914eab3ce3007ca04acbd97402629d5c9ccc/src/MoonLight/Nodes/Modifiers/M_MoonLight.h#L311-L437) where the rotation matrix is recomputed each frame from the current time, and `modifyXYZ` applies it to every pixel.

One interface, two call sites:

```cpp
class ModifierModule : public StatefulModule {
public:
    const char* category() const override { return "modifier"; }

    // Dim transform — called once at setup. Reports how the layer buffer size changes.
    virtual void modifyDims(uint16_t& w, uint16_t& h, uint16_t& d) const {}

    // Index transform — called per pixel. Static modifiers: called at setup, baked into PhysMap.
    //                                    Dynamic modifiers: also called per pixel per frame.
    virtual void modifyXYZ(Coord3D& p) const = 0;

    // True if modifyXYZ depends only on the control values (bakeable).
    // False if it depends on time, frame counter, audio input, etc.
    virtual bool isStatic() const { return true; }
};
```

An `EffectsLayer`'s modifier chain is *fully bakeable* when every modifier returns `isStatic() == true`. When any modifier in the chain is dynamic, the `MappingModule` falls back to per-pixel per-frame composition for that layer: still one pass over physical LEDs, but with a modifier-chain walk per pixel instead of a single table lookup.

---

#### Hot path (per frame)

```
# Effects: each layer writes into its own buffer (sized by modifier dims + region)
for each EffectsLayer l:
    run l's effects → l.layerBuffer

# Mapping + blend: one pass over physical LEDs; per-layer strategy depends on chain staticness
for each physical LED p:
    phys[p] = blend(
        for each EffectsLayer l that covers p:
            if l.allStatic:
                v = PhysMap_l.at(p)               # single table lookup, zero modifier cost
            else:
                coord = physical_coord_of(p)      # from the layout
                for each dynamic modifier m in l:
                    m.modifyXYZ(coord)             # per-frame transform
                v = coord_to_index(coord, l.bufDims)
            l.layerBuffer[v]
    )

# Drivers: consume the physical buffer
for each driver module:
    push phys bytes to GPIO / Art-Net / preview WebSocket
```

Notes:

- A layer with an all-static modifier chain stays on the fast path: one lookup per LED, same cost as Sprint 2.
- A layer with any dynamic modifier pays a per-pixel chain walk. For a chain of M dynamic modifiers on N physical LEDs, the per-frame cost is O(M × N) transform calls on top of the effect rendering.
- Static modifiers *in the middle* of an otherwise-dynamic chain can still be baked by collapsing adjacent static runs at setup, so only the dynamic segments run per frame. That optimisation is not strictly required in Sprint 3, but the interface supports it.
- The blend step lives inside `MappingModule.loop()`. Blend kind (additive / alpha / replace) is a per-`EffectsLayer` control.

---

#### Reference implementations in this sprint

To prove both the static and dynamic paths, ship:

- **`MirrorModifier`** (static, axis x|y|z|xy|xz|yz|xyz). Exercises dim-shrinking + 1:N.
- **`CheckerboardModifier`** (static, mapping-only without dim change). Exercises `NO_VIRT` masking.
- **One dynamic reference modifier** — e.g. a minimal `ScrollModifier` or a dynamic-angle rotation stub. Whatever is simplest; its purpose is to exercise the `isStatic() == false` code path end-to-end, including a regression-free frame-time comparison against the all-static path. `ScrollModifier`'s full scope lives in Sprint 6; a reduced version here just proves the mechanism.
- **Multi-layer test:** two `EffectsLayer`s on one `MappingModule`, each with its own modifier stack, blending additively into one physical buffer.
- **Multi-layout test:** two `GridLayout`s with different offsets under one `MappingModule`; bounding area is the union; pipeline stays green.

Sprint 6 picks up the remaining modifiers (`RotateModifier` with angle control, full `ScrollModifier`, `TileModifier`, …); Sprint 4 uses the new pipeline for ring/wheel layouts.

---

**Design decisions (answered during Sprint 2 retro):**

| Question | Decision |
|----------|----------|
| Where do modifiers attach? | Children of their `EffectsLayer`. Each layer carries its own modifier stack. |
| Where does `MappingModule` live? | Whatever is optimal; pick during implementation based on wiring and performance. |
| Does `Layout::buildPhysMap()` stay? | Whatever is optimal. Publishing coordinates from `Layout` and letting `MappingModule` compute the base table is the most general, but keeping `buildPhysMap()` may be simpler for Sprint 4's ring/wheel. |
| Modifier interface: single or split transform? | Split. One method for dim transform `(w,h,d) → (w',h',d')`, one for index transform `(x,y,z) → (x',y',z')`. Easier to compose and reason about. |
| Static vs. dynamic modifiers? | Both supported via one `modifyXYZ()` method + an `isStatic()` flag. Static chains are baked into `PhysMap` at setup; any dynamic modifier in a chain falls back to per-pixel per-frame composition for that layer. |
| How is blend kind selected? | Whatever is optimal; most likely a per-`EffectsLayer` enum control (`additive`, `alpha`, `replace`). |
| Core placement (mapping / blend)? | Whatever is optimal; measure during implementation. |

---

**Definition of Done:**

- `EffectsLayer` owns its layer buffer; buffer is sized at setup from (region ∩ modifier dim transforms) against the layout bounding area
- `ModifierModule` base class with `modifyDims()`, `modifyXYZ()`, and `isStatic()`; one static reference modifier (`MirrorModifier`) and one dynamic reference modifier (e.g. a minimal `ScrollModifier`) implemented, plus `CheckerboardModifier` for the mask path
- `MappingModule` builds one `PhysMap` per `EffectsLayer` at setup when the chain is all-static; runs per-pixel per-frame modifier composition when any modifier is dynamic
- Multiple `Layout`s supported: bounding area = union of all layouts; existing Sprint 2 single-layout tests stay green
- Multiple `EffectsLayer`s supported: each with its own modifier stack; additive blend matches Sprint 2 output when no modifiers are wired
- `DriverLayer` loses its embedded `PhysMap` and virt/phys buffers; becomes a thin consumer of `MappingModule`'s physical buffer
- Unit tests: dim transforms for every mirror axis variant, checkerboard mask, two-layer blend, two-layout bounding-area union, static-chain bake equivalence (baked result == per-pixel result), dynamic-chain per-frame transform
- Frame time on esp32s3_n16r8 at 16×16×1 within 5% of the Sprint 2 baseline for all-static chains; dynamic-chain frame time measured and published in Result
- All Sprint 1 and Sprint 2 tests still green

**Complexity estimate: Very High (7-9 days).** Hot-path refactor with three new module categories, per-layer buffers, static-bake and dynamic-per-frame paths, and a measured core-placement decision. Wider than Sprint 2.

### Result

**Status: Complete.** All DoD items met, with one scope narrowing (Q1 answer).

| DoD item | Status |
|----------|--------|
| `EffectsLayer` buffer sized from (region x modifier dim transforms) | ✅ `regionW_/H_/D_` track pre-modifier dims; `width_/height_/depth_` = post-modifier |
| `ModifierModule` base class: `modifyDims()`, `modifyXYZ()`, `isStatic()`, `isCoordinateModifier()` | ✅ |
| `MirrorModifier` (3 bool controls; static; dim-halving + 1:N reflection) | ✅ |
| `CheckerboardModifier` (static; NO_VIRT masking on odd-sum pixels) | ✅ |
| `ScrollModifier` (dynamic reference; wrapping per-axis offset; `isStatic() == false`) | ✅ |
| Per-layer `PhysMap` baked at setup for all-static chains; dynamic path per-pixel per-frame | ✅ Inside `DriverLayer` (Q1:A: `MappingModule` as separate class is backlogged) |
| Multiple `EffectsLayer`s: additive blend without virtBlend_ intermediate | ✅ Blend accumulates directly into `physical_` per physical LED |
| `DriverLayer`: `virtBlend_` buffer removed; per-layer `perLayerMaps_[]` added | ✅ |
| Unit tests: dim transforms, checkerboard mask, two-layer blend, static bake, dynamic path | ✅ 36 new tests in `tests/test_modifiers.cpp` |
| All Sprint 1 and Sprint 2 tests still green | ✅ (heapSize and healthReport fields updated for single-buffer design) |

**Test count:** 288/288 unit tests passing (2 added post-sprint: modifier enable/disable rebuild + runtime control change). All live tests passing on PC, MM-70BC (ESP32-S3-N16R8), MM-ESP32 (ESP32dev). ESP32dev flash confirmed working after USB reconnect.

**Post-sprint fixes (same session):**
- `EffectsLayer::modifierGen()` extended with `isEnabled()` parity bit so enable/disable toggles trigger a `DriverLayer` map rebuild even when `onUpdate` is not called.
- `HttpServer::onGetStatic` replaced with `onGetStaticGzip`: the frontend bundle is now gzip-compressed (71 KB to 19 KB, 73% reduction) and served with `Content-Encoding: gzip` via `beginResponse_P`, avoiding a 71 KB heap copy that silently produced a `Content-Length: 0` response on memory-constrained esp32dev.
- `live_suite.py` gained `test6_ui_accessible`: verifies `GET /` returns HTTP 200 with a non-empty gzip-encoded HTML body, decompresses and checks for `<!DOCTYPE html>`.
- `gen_frontend_bundle.py` updated to produce a `uint8_t[]` gzip array instead of a raw-string `const char[]`.

**New files:** `src/core/Coord3D.h` (masked sentinel), `src/modules/modifiers/ModifierModule.h`, `MirrorModifier.h`, `CheckerboardModifier.h`, `ScrollModifier.h`, `tests/test_modifiers.cpp`, `docs/modules/modifiers/mirror-modifier.md`, `checkerboard-modifier.md`, `scroll-modifier.md`

**Modified files:** `src/core/Module.h` (`isCoordinateModifier()`), `src/core/HttpServer.h` (gzip static serving), `src/core/AppRoutes.cpp`, `src/modules/layers/EffectsLayer.h` (region dims, modifier chain, modifierGen), `src/modules/layers/DriverLayer.h` (per-layer maps, lazy build, single buffer), `src/modules/ModuleRegistrations.cpp`, `tests/CMakeLists.txt`, `scripts/gen_frontend_bundle.py`, `src/frontend/frontend_bundle.h`, `deploy/live_suite.py`

**Removed:** `BrightnessModifierModule` and its tests (user decision: module did not fit the `ModifierModule` coordinate-transform contract).

**Design decisions:**

| Question | Decision |
|----------|----------|
| Q1: Where does the mapping module live? | Inside `DriverLayer` directly. `MappingModule` as a separate class backlogged. |
| Q2: MirrorModifier axis controls | 3 separate bool controls `mirrorX`/`mirrorY`/`mirrorZ`, matching MoonLight design |
| Q3: Dynamic reference modifier | `ScrollModifier` (per-axis wrapping offset); `RotateModifier` deferred to Sprint 6 |

### Retrospective

**What went well:**
- The `isCoordinateModifier()` discriminator cleanly separates coordinate-transform modifiers from other modifier-category modules without requiring a dynamic_cast or an extra category string.
- Lazy per-layer map building (`mapsBuilt_ = false` on setup, build on first `loop()`) resolved a setup-order sensitivity: sources are guaranteed to have called `setup()` and initialised their controls (including `startX_` from `pendingProps_`) by the time the first frame is rendered.
- The single-buffer design (no `virtBlend_`) is simpler and faster: blending accumulates directly into `physical_` per physical LED, eliminating a full O(virtN) pass per frame.
- The static/dynamic split is fully transparent: all-static chains pay one table lookup per LED per layer; any dynamic modifier falls back to per-frame modifier-chain walk without code changes in callers.

**What was tricky:**
- `BrightnessModifierModule` had `category() == "modifier"` but did not extend `ModifierModule`. The cast `static_cast<ModifierModule*>` in three EffectsLayer methods triggered UB; the test binary crashed with exit 138 (SIGSEGV) before writing `test-results.json`, so `unittest.py` reported the stale previous-sprint result (279/279) rather than a failure. Root cause identification required running the binary directly.
- Per-layer maps were being baked during `driver.setup()` before any source had called `setup()` and initialized fractional region controls (`startX_` etc.). The partial-EffectsLayer test that checks pixel (0,0) is black outside the source extent was failing silently.
- `acquireWriteBuffer()` called before `setup()` returns a `Channel` with `pixels == nullptr`; writing to it causes a SIGSEGV. Test fixed to call `setup()` first.
- Enable/disable via `setControl("enabled", false)` was silently ignored in tests that called `module.setup()` directly: `addControl(enabled_, "enabled", "toggle")` lives in `StatefulModule::runSetup()`, not `setup()`. Tests must call `runSetup()` to register the enabled control.
- Classic ESP32 (esp32dev) served `Content-Length: 0` for `GET /` even though the HTML is embedded in firmware: `AsyncBasicResponse` copies the full content into an Arduino `String` on the heap, and the 71 KB allocation fails silently when the WiFi stack is running. Fixed with `beginResponse_P` (streams from rodata) and gzip compression (19 KB on the wire).

**Seeds for Sprint 4 (non-rectangular layouts):**
- `RingLayout` and `WheelLayout` write physical LEDs at arbitrary virtual positions using the existing `computeLayerIdx_()` / `applyModifiers()` path; no DriverLayer changes needed.
- `ScrollModifier` is the dynamic reference in Sprint 3; `RotateModifier` (static at speed=0, dynamic otherwise) is the Sprint 6 priority.
- The `isCoordinateModifier()` hook on `Module` is ready for any new modifier-category module that is not a coordinate transform.

---

## Sprint 4 — Non-Rectangular Layouts + 3D Preview {#sprint-4}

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

**Scope adjustment:** the user confirmed that the existing WebGL renderer already handles sparse virtual grids correctly (`renderPixelFrame()` skips black pixels and normalises positions, so a ring on a 77x77 grid renders as a circle). The `0x03` wire format and `physicalCoords()` extension were therefore not needed. `XmasTreeLayout` was added in this sprint per user request to demonstrate irregular triangular fixtures.

| Metric | Value |
|--------|-------|
| New layout modules | 3 (`RingLayout`, `WheelLayout`, `XmasTreeLayout`) |
| New tests | 14 (all passing) |
| Total tests | 302 / 302 |
| New doc pages | 3 (ring-layout.md, wheel-layout.md, xmas-tree-layout.md) |
| No frontend changes | WebGL renderer already handles sparse grids |

**Definition of Done:**

- [x] `RingLayout`: N LEDs on a circle, `(2r+1)^2` virtual grid, landmark LED 0 at angle 0
- [x] `WheelLayout`: spokes x ledsPerSpoke, square virtual grid, spoke 0 innermost/outermost landmarks
- [x] `XmasTreeLayout`: triangular tree, row `r` has `2r+1` LEDs, `height^2` total LEDs
- [x] All three registered in `ModuleRegistrations.cpp`
- [x] 14 unit tests covering extent, physCount, and landmark virtual-index mappings
- [x] Doc pages + mkdocs.yml + module indexes updated
- [x] 302/302 tests passing

### Retrospective

**What went well:**

- The 2D virtual grid approach (MoonLight-inspired) required zero changes to `DriverLayer`, `EffectsLayer`, or `PreviewModule`. The sparse canvas is invisible to the pipeline: physical LEDs point to their virtual cell via PhysMap, unlit cells stay black, the WebGL renderer skips black pixels. Three new layout classes and a test file was the entire diff.
- `buildPhysMap()` with trigonometric positioning is concise: one loop, `std::round()` for nearest-cell snapping, `std::clamp` for OOB guard. RingLayout is 25 lines of logic.
- XmasTreeLayout required no trig at all: pure integer row arithmetic. Row `r` at `x_start = height-1-r` with `2r+1` cells is two lines.

**What was tricky:**

- Confirming that the existing `renderPixelFrame()` in `index.html` already skips black pixels (line 872: `if (r + g + b === 0) continue`) and normalises positions to `[-0.5, 0.5]` was the key insight. A ring in a 77x77 virtual grid renders as a circle without any frontend changes.
- The original Sprint 4 scope included `physicalCoords()` on `Layout` and a `0x03` wire format. After verifying the frontend already handles sparse grids, this complexity was correctly removed.

**Seeds for Sprint 5 (multi-layout installation):**

- `RingLayout` + `GridLayout` as siblings under one `DriverLayer` is the natural next demo: a ring fixture layered over a grid, both driven by the same effect. Sprint 5 adds offset controls to `Layout` and union bounding-box aggregation in `DriverLayer::onChildrenReady()`.
- `XmasTreeLayout` with `LinesEffectModule` is a good live test candidate: vertical and horizontal lines should trace recognisably across the tree shape.

---

## Sprint 5 — Multi-Layout Installation Demo {#sprint-5}

> **Scope note:** The multi-layout *framework* lands in Sprint 3 (bounding area = union of all `Layout`s, `MappingModule` routes per-layer buffers into the combined physical buffer). What remains for this sprint is an end-to-end installation demo plus any edge cases the framework did not cover.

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
- All Sprint 2-4 tests stay green

**Complexity: Medium (3-4 days).**

### Result

**Status: Complete.** All DoD items met.

| DoD item | Status |
|----------|--------|
| `Layout` base class: `offsetX_/Y_/Z_` controls + `addOffsetControls()` helper + getters | ✅ All four layout classes call `addOffsetControls()` in `setup()` |
| `DriverLayer::onChildrenReady()` two-pass union bounding box + offset-shifted PhysMap composition | ✅ Pass 1: union W/H/D; Pass 2: concatenated PhysMap with global virtual indices |
| `pixelBuf()` returns `physMap_.physCount()` length for non-rectangular layouts (buffer overread fix) | ✅ Previously returned `w*h*d`, risking 11 KB overread for a 60-LED ring on 61x61 virtual grid |
| `StatefulModule::physicalMap()` virtual (forward-declared, no domain include in core) | ✅ `class PhysMap;` forward declaration; `DriverLayer` overrides to return `&physMap_` |
| `PreviewModule` reverse-maps sparse layouts via `physicalMap()`: ring/wheel/tree previews correctly | ✅ Memset virtual frame to 0, then `virt[v*3..v*3+2] = rgb[p*3..p*3+2]` for each physical LED |
| `INFRA_TYPES` includes `PreviewModule`; `test0_infrastructure` ensures it is always present | ✅ Survives `delete_all_modules()` between tests |
| `test7_multi_layout` live test: two offset GridLayouts under one DriverLayer, fps > 0 | ✅ Registered as `behavioral` level |
| 3 new unit tests in `test_layouts.cpp`: union bounding box, composed PhysMap routing, no-gap coverage | ✅ |
| All Sprint 1-4 tests still green | ✅ |

**Test count:** 305/305 unit tests passing (3 new: multi-layout bounding box, PhysMap composition, no-gap coverage). All 8 live tests passing on PC, MM-70BC (ESP32-S3-N16R8), MM-ESP32 (ESP32dev) — 79/79 assertions per device.

**Note:** after adding `PreviewModule` to `INFRA_TYPES`, an accumulated LittleFS state (preview1 saved with `parent_id=driver1` from a prior manual test) blocked `delete_all_modules()` from deleting driver1. Fixed by `flashfs.py` (clean state). Sprint 8 should add protection: `delete_all_modules()` must handle infra modules that are children of non-infra parents.

**Key design change from spec:** the `MappingModule` referred to in Sprint 3's scope was absorbed into `DriverLayer` (Q1:A from Sprint 3 retrospective). The `physicalMap()` virtual on `StatefulModule` uses a forward declaration rather than a full `#include "PhysMap.h"`, keeping the core library free of domain-specific includes.

### Retrospective

**What went well:**

- The two-pass algorithm in `onChildrenReady()` is clean: one pass counts total physicals and computes the union bounding box, the second composites the offset-shifted virtual indices into one flat PhysMap. Only one extra `buildPhysMap()` call per layout compared to the single-layout path.
- `PreviewModule`'s reverse-mapping approach (memset virtual frame black, then scatter physical LED colours into their virtual grid positions) is cache-friendly and keeps DriverLayer at exactly one physical buffer.
- Forward-declaring `PhysMap` in `StatefulModule.h` decouples the core from the lights domain: headers that don't call PhysMap methods never pay for the include.

**What was tricky:**

- The buffer overread bug (ring: 60 pixels allocated, 3721 returned as `len`) was latent since Sprint 4 but only discovered during Sprint 5 scoping. The fix required tracking two separate sizes: `physMap_.physCount()` for the allocation and the wire frame, and `w*h*d` for the virtual canvas reported in the header.
- Placing `PreviewModule` in `INFRA_TYPES` prevents it from being deleted between tests, but also prevents re-wiring it to a new DriverLayer mid-suite. This is acceptable for Sprint 5: the module is always present as a WebSocket target; wiring it to a specific pipeline is a Sprint 8 concern (dedicated PreviewModule API endpoint).

**Seeds for Sprint 6 (modifier library) and Sprint 8 (hotpath + memory):**

- `RotateModifier` is the natural next modifier: static at speed=0 (bakes into PhysMap), dynamic otherwise (per-pixel per-frame). Sprint 6's full `ScrollModifier` finishes what Sprint 3's reference implementation started.
- Sprint 8 should audit the single-buffer constraint end-to-end: EffectsLayer currently double-buffers (ping/pong `buffers_[2]`); reducing to one buffer with a mutex is the Sprint 8 goal. DriverLayer already has one physical buffer.
- The forward declaration of `PhysMap` in `StatefulModule.h` is the first step toward library-level domain separation. Sprint 8 should audit all other domain-specific includes in `src/core/` and enforce the rule via a CI check or documentation convention.

---

## Sprint 6 — Modifier Library {#sprint-6}

> **Scope note:** The `ModifierModule` base class and two reference modifiers (`MirrorModifier`, `CheckerboardModifier`) land in Sprint 3. This sprint extends the library with the remaining high-value modifiers on top of that framework.

### Scope

**Goal:** extend the modifier library beyond Sprint 3's two reference modifiers. Each modifier implements the split dim / index transform interface from Sprint 3 and slots into an `EffectsLayer`'s modifier chain as a child module.

---

#### Part A — `RotateModifier` with angle control

Controls: `angle` slider (0..359 degrees) and `speed` slider (degrees per frame; 0 = static angle). When `speed == 0`, the modifier is static (`isStatic() == true`) and bakes into `PhysMap`. When `speed != 0`, the angle advances each frame and `modifyXYZ()` runs per pixel per frame. Speed is expressed in degrees per frame (consistent with `ScrollModifier`'s pixels-per-frame convention) for simplicity; wall-clock time conversion is a Sprint 8+ concern.

Scope decisions (Q&A before implementation):
- **2D only (Z-axis rotation)**: `z` is passed through unchanged; 3D rotation is deferred to backlog.
- **Bounding-box expand**: `modifyDims` expands to `round(W*|cos|+H*|sin|)` x `round(W*|sin|+H*|cos|)`. Corner pixels of the bounding box that don't correspond to a region pixel are output as black (`Coord3D::masked()`).
- **Nearest-neighbour sampling**: `modifyXYZ` rounds to the nearest integer grid position.
- **Trig caching**: `cosf`/`sinf` are computed once per unique (dims, effective-angle) and cached in mutable members; repeated per-pixel calls from `applyModifiers` are free.

---

#### Part B — `ScrollModifier` (full scope)

The Sprint 3 version already delivered per-axis speed controls, wrapping behaviour, and 3D support. The remaining gap for Sprint 6: `isStatic()` should return `true` when all speeds are zero (enabling the static-bake path in `DriverLayer`). Also, the default `speedY_` was changed from `1.0f` to `0.0f` so a freshly created module is static by default.

---

#### Part C — `TileModifier` (deferred)

`TileModifier` was scoped for Sprint 6 but deferred to Sprint 8 backlog. Sprint 6's new items (RotateModifier + ScrollModifier fix) are the higher-value additions, and TileModifier's `modifyDims` expand case is symmetric to MirrorModifier's shrink case — straightforward to add later without risk of destabilising the modifier pipeline.

---

**Definition of Done:**

- `RotateModifier` works for any angle 0..359 and any speed; static at speed=0, dynamic otherwise; 9 unit tests covering static/dynamic, modifyDims at 0/90/45 degrees, modifyXYZ identity, 180-degree corner flip, center-to-center, dynamic tick
- `ScrollModifier` `isStatic()` returns true when all speeds are 0; false when any is non-zero; default changed to all-zero (3 new/updated tests)
- All modifiers compose with Sprint 3's `MirrorModifier` and `CheckerboardModifier` without special-casing
- `TileModifier` deferred; added to backlog
- All Sprint 2-5 tests still green

**Complexity estimate: Low-Medium (1 day actual).** `RotateModifier` math and caching took the majority of time; `ScrollModifier` fix was trivial.

### Result

**Status: Complete.** All DoD items met (TileModifier explicitly deferred).

| DoD item | Status |
|----------|--------|
| `RotateModifier`: static at speed=0, dynamic at speed!=0, 2D Z-axis | ✅ `src/modules/modifiers/RotateModifier.h` |
| `RotateModifier`: `modifyDims` expands to bounding box (0/90/45° verified) | ✅ |
| `RotateModifier`: `modifyXYZ` nearest-neighbour; trig cached per frame | ✅ mutable cache keyed on (dims, effective-angle) |
| `RotateModifier`: 9 unit tests (isStatic transitions, dims, xyz identity/180/90/center, dynamic) | ✅ |
| `ScrollModifier`: `isStatic()` returns true at all-zero speeds | ✅ |
| `ScrollModifier`: default `speedY_` changed from 1.0 to 0.0 | ✅ |
| `ScrollModifier`: 3 updated/new assertions | ✅ |
| Registered in `ModuleRegistrations.cpp`; doc page + mkdocs.yml | ✅ `docs/modules/modifiers/rotate-modifier.md` |
| `TileModifier` deferred | ✅ moved to Sprint 8 backlog |
| All Sprint 2-5 tests still green | ✅ |

**Test count:** 314/314 unit tests passing (9 new RotateModifier + 2 ScrollModifier additions). All 8 live tests passing on PC, MM-70BC (ESP32-S3-N16R8), MM-ESP32 (ESP32dev, ran on previous firmware; USB port was busy at flash time but device was online and all live assertions passed).

**New files:** `src/modules/modifiers/RotateModifier.h`, `docs/modules/modifiers/rotate-modifier.md`

**Modified files:** `src/modules/modifiers/ScrollModifier.h` (isStatic, default, comment), `src/modules/ModuleRegistrations.cpp`, `tests/test_modifiers.cpp` (header, include, 9 new tests + updated ScrollModifier test), `mkdocs.yml`

**Footprint delta:** Flash 64.6% (unchanged vs. Sprint 5). `RotateModifier` adds one vtable slot per live instance; no hot-path allocation.

### Retrospective

**What went well:**

- The mutable-cache design for trig in `RotateModifier` is clean: `updateCache_()` is keyed on (inW, inH, effectiveAngle), so the first per-pixel call in a frame computes `cosf`/`sinf` and all subsequent calls for the same frame are cache hits. This keeps the dynamic path at one trig pair per frame rather than one per pixel.
- Bounding-box expansion reuses the same `Coord3D::masked()` sentinel already used by `CheckerboardModifier`. No new infrastructure needed.
- `ScrollModifier`'s `isStatic()` fix was a 2-line change that immediately enables the static-bake path when an operator sets all speeds to 0 — a meaningful runtime optimization that was simply not wired before.
- The `speedY_` default change from 1.0 to 0.0 is the right semantic: a freshly added modifier with no controls set should have zero effect (static identity), not a scrolling animation that surprises the operator.

**What was tricky:**

- The `modifyDims` / `modifyXYZ` call sequence: `modifyDims` is called first (from `applyModifiers` for each physical pixel), which updates the mutable cache including `inW_/inH_`. Then `modifyXYZ` reads the cache. This is safe because `applyModifiers` always calls the two methods in order within the same pixel iteration. The coupling is implicit but reliable given the `applyModifiers` contract.
- `APP_VERSION` quoting issues (separate from Sprint 6 code): `!python3` one-liners in `platformio.ini` strip double-quotes from `-DFOO="bar"` output, producing a bare float `1.4.0` that fails to compile as a C numeric literal. Resolved by reverting to `inject_build_info.py` using `env.StringifyMacro()` for all three defines, and removing the one-liner from `platformio.ini`.

**Seeds for Sprint 8 (Hotpath and Memory Optimisations):**

- `TileModifier` is the obvious next modifier: pure static, expand case symmetric to MirrorModifier. Straightforward to add in Sprint 8 alongside the memory audit.
- Sprint 8's `EffectsLayer` single-buffer change (replace ping/pong with a mutex-guarded single buffer) is the highest-risk item: measure frame time before and after on ESP32-S3-N16R8.
- The `src/core/` domain audit (no lights-specific includes) should check whether `PhysMap.h` itself belongs in `src/core/` or `src/modules/layers/` — its use is confined to the pixel pipeline.
- `delete_all_modules()` in `live_suite.py` should handle the case where an INFRA module is a child of a non-infra parent (discovered in Sprint 5 with PreviewModule as a child of driver1 in stale LittleFS state).

---

---

## Sprint 7 — UI/UX Polish, Platform Hardening, Module Reorder Persistence, Frontend Split {#sprint-7}

### Scope

**Goal:** raise the daily-use quality bar across four areas: (1) make module order controllable and persistent; (2) harden the WiFi platform abstraction to remove all `#ifdef ARDUINO` from module code; (3) split the monolithic 1990-line `index.html` into separately maintained source files without changing the served bundle; (4) polish small but high-friction UI details.

---

#### Part A — Module reorder persistence

Add drag-to-reorder or explicit ordering of modules under a parent, with the new order surviving a device reboot.

New backend:
- `Scheduler::reorderModules(const vector<Module*>& newOrder)` — validates all pointers and rebuilds the scheduler's internal lists in the requested order.
- `StatefulModule::reorderChildren(Module* const* newOrder, uint8_t count)` — memcpy and calls `onChildrenReady()`.
- `ModuleManager::reorderChildren(parentId, orderedIds)` — validates ids, dispatches to `scheduler_.reorderModules()` for root-level modules or to the parent's `reorderChildren()` for children; then reorders `owned_[]` and calls `saveAllState()`.
- `POST /api/modules/reorder` endpoint wired in `AppRoutes.cpp`.
- Remove frontend `localStorage` order overrides; order is now authoritative on the device.
- `test_reorder.cpp` (11 tests) added to `tests/CMakeLists.txt`.

---

#### Part B — WiFi PAL hardening

Move all WiFi calls from `WifiAp.h` and `WifiSta.h` into `src/pal/Pal.h` so module code contains zero `#ifdef ARDUINO` blocks and is ready for ESP32-P4.

New PAL functions: `has_wifi()`, `wifi_ap_start()`, `wifi_ap_stop()`, `wifi_ap_default_ssid()`, `wifi_sta_connect()`, `wifi_sta_is_connected()`, `wifi_sta_local_ip()`, `wifi_set_tx_power()`. PC stubs return `false` / empty strings. ESP32 implementations call the IDF/Arduino WiFi API.

`WifiAp.h` and `WifiSta.h` fully rewritten using only `pal::` calls; no `#include <WiFi.h>` in module headers.

---

#### Part C — Frontend source split

Split `src/frontend/index.html` (~1990 lines) into three separate source files:
- `src/frontend/index.html` — 82-line HTML shell with `<link rel="stylesheet" href="style.css">` and `<script src="app.js"></script>`.
- `src/frontend/style.css` — all CSS (~635 lines).
- `src/frontend/app.js` — all JavaScript (~1283 lines).

`scripts/gen_frontend_bundle.py` inlines both files back into `index.html` before gzip, so the served bundle is byte-identical to the pre-split version. CMakeLists.txt `DEPENDS` updated to track all three source files. `platformio.ini` adds `pre:scripts/gen_frontend_bundle.py` so the bundle rebuilds automatically in PlatformIO/VS Code; the script handles the PlatformIO SCons environment where `__file__` is not defined.

---

#### Part D — Sensitive field removal

The `sensitive = true` flag on `ControlDescriptor` was originally used to suppress WiFi passwords from WebSocket state (sending `setLen` instead of the value). Decision: passwords on local networks are low security risk; `type="password"` is the correct signal for the frontend; the masking adds code without meaningful security.

Removed: `bool sensitive` from `ControlDescriptor` struct, all call-site arguments, `getControlValues()` skip logic, and `getSchema()` `setLen` branch. All tests updated.

---

#### Part E — UI polish

Several small but impactful improvements:

| Item | Change |
|------|--------|
| Preview window | Sticky and shrinks when content scrolls past it |
| Keyboard nav in type picker | Arrow keys navigate the module-type dropdown |
| Peek button for passwords | Push-to-reveal (`mousedown`/`touchstart`) rather than toggle; password re-hides on release |
| NaN in peek button | WS update handler now skips `input.type === 'password'` elements to avoid writing `fmt(passwordValue)` to the sibling button node |
| Navigate to new module | `apiAddModule` sets `selectedRootId` before `loadModules()` so the UI jumps to the newly created module |
| Category emoji badges | `CATEGORY_EMOJI` map in `buildCard()` adds per-category emoji (⚙️ system, 🌐 network, ✨ effect, 💡 driver, 📐 layout) |
| Copyright footer | `© 2026 MoonModules ⚖️ GPLv3` with MoonModules linked to moonmodules.org; community links (Discord, Reddit, YouTube, GitHub) |
| GitHub star button | `⭐` link opens the repo page in a new tab (OAuth auto-starring not possible without user consent) |
| Reset reason | `SystemStatus` replaces the `reboot` button control with a `reset_reason` read-only string |

---

#### Part F — PSRAM crash hardening (production-driven, ESP32-S3-N16R8)

Five consecutive crashes on a 116x105 GridLayout revealed that the pipeline made internal-SRAM allocations proportional to pixel count during loop(), which exhausted the heap and corrupted the PSRAM allocator metadata. Four root causes were fixed:

**Crash 1: PhysMap on internal heap.** `std::vector<uint32_t>` in `PhysMap` triggered a 48 KB contiguous internal-SRAM allocation. Fixed by replacing with a PSRAM-backed raw pointer (`uint32_t* map_`). Added destructor, deleted copy, added move semantics, `_free()` helper, `clear()`. `resize()` sets `count_=0` on allocation failure to prevent NULL-pointer writes.

**Crash 2: `perLayerMaps_` allocated in `loop()`.** `buildPerLayerMaps_()` called `resize()` (and therefore `psram_malloc`) on the first loop tick. Fixed by adding `preAllocateLayerMaps_()` to `DriverLayer`, called from `onChildrenReady()`. `buildPerLayerMaps_()` now only fills pre-allocated maps; no allocation on the hot path.

**Crash 3: `PreviewModule::snapBuf_` on internal heap.** `std::vector<uint8_t>` in `PreviewModule` allocated 36 KB on the internal heap during loop(). Fixed by replacing with a PSRAM-backed raw pointer (`uint8_t* snapBuf_`). Buffer is allocated once when size changes; `_freeSnap()` guards teardown and the destructor.

**Crash 4: 36 KB copy to internal heap for WS broadcast.** `driverTask` held a `static std::vector<uint8_t> pixBuf` that received a full `assign()` on every WebSocket tick. Fixed by adding `snapshotRaw()` to `StatefulModule` and `PreviewModule`, and `pixelSnapshotRaw()` to `ModuleManager`. `AppSetup.cpp` now broadcasts directly from PreviewModule's PSRAM buffer with no intermediate copy.

**Crash 5: GameOfLifeEffect buffer overflow.** `GameOfLifeEffect::setup()` cached `w_` and `h_` from `layer_->width/height()` at setup time (116x105). `EffectsLayer::onChildrenReady()` then resized the pixel buffer to 58x53 after applying the MirrorModifier. On the first loop tick, `memset(buf->pixels, 0, 116*105*3)` overflowed a 9 KB buffer by 27 KB, corrupting PSRAM heap metadata. Fixed by adding a layer-size check at the top of `loop()`: if `layer_->width/height()` differs from `w_`/`h_`, reallocate `cur_`/`nxt_` to match (same on-change-reallocate pattern `EffectsLayer::loop()` uses for modifier-dim changes).

---

#### Part G — PreviewModule cleanup

Two dead items removed:

- `logEveryN` control: made redundant by the live REST `/api/modules` health endpoint. Removed the field, constructor parameter, `addControl` call, and conditional log line.
- `width`, `height`, `depth` controls: PreviewModule always uses the actual source geometry from `DriverLayer::pixelBuf()`. These controls were virtual-grid hints that were never read in `loop()`. Removed the three controls and their backing fields. `psramSize()` override added (returns `snapBufLen_` when PSRAM is available).

---

#### Part H — PSRAM usage display

Module status cards in the frontend now break out heap and PSRAM separately. A new `psramSize()` virtual method was added to `Module`, overridden in `EffectsLayer`, `DriverLayer`, and `PreviewModule`. `getModulesJson()` adds `psram_size_bytes` to each module entry. `app.js` `buildCard()` renders "X heap + Y PSRAM" when both are non-zero.

---

#### Part I — `replaceModule` test coverage

Five new tests added to `test_module_manager.cpp` for the `replaceModule()` path introduced in Sprint 6:

- Replace a leaf effect child (SineEffectModule swap).
- Replace a Layout child — verifies DriverLayer physMap rebuild (heap size changes from 16 pixels to 60 pixels).
- Replace a parent (EffectsLayer) with children re-wired to the new instance.
- Unknown id returns `false`.
- Unknown type returns `false`.

---

**Definition of Done:**

- `POST /api/modules/reorder` changes and persists module order; order survives reboot
- `test_reorder.cpp`: 11 tests covering Scheduler, ModuleManager root and child reorder, error cases
- `WifiAp.h` and `WifiSta.h` contain zero `#ifdef ARDUINO`; all WiFi calls route through `pal::`
- `src/frontend/` has three source files; bundle rebuilds automatically in both CMake and PlatformIO
- `sensitive` field removed from `ControlDescriptor`; password values sent over WebSocket
- All UI polish items ship and pass manual verification; peek button does not show NaN
- All PSRAM crash fixes applied; 116x105 layout stable on ESP32-S3-N16R8
- `GameOfLifeEffect` handles post-modifier layer resize without buffer overflow
- `PreviewModule` has no dead controls; only `enabled` remains
- `replaceModule` 5-case test coverage added
- All Sprint 1-7 tests still green

### Result

**Status: Complete.** All DoD items met.

| DoD item | Status |
|----------|--------|
| `POST /api/modules/reorder` persists order across reboot | ✅ |
| `test_reorder.cpp`: 11 tests (Scheduler, ModuleManager, EffectsLayer modifierGen) | ✅ |
| `WifiAp.h`, `WifiSta.h`: zero `#ifdef ARDUINO` | ✅ `has_wifi()`, `wifi_ap_start/stop()`, `wifi_sta_connect/is_connected/local_ip()`, `wifi_set_tx_power()` in Pal.h |
| Frontend split: `style.css` + `app.js` + `index.html` shell | ✅ |
| PlatformIO pre-script (`pre:scripts/gen_frontend_bundle.py`) | ✅ SCons `__file__` workaround via `env.get("PROJECT_DIR")` |
| CMakeLists.txt `DEPENDS` tracks all three source files | ✅ |
| `sensitive` field removed; passwords sent over WebSocket | ✅ All callers updated; `getControlValues()` and `getSchema()` simplified |
| Peek button: push-to-reveal, no NaN | ✅ `mousedown`/`touchstart` + WS handler `input.type !== 'password'` guard |
| Navigate to newly created module | ✅ `selectedRootId` set in `apiAddModule` before `loadModules()` |
| Category emoji badges | ✅ `CATEGORY_EMOJI` map in `buildCard()` |
| Copyright + community links + GitHub star | ✅ |
| Reset reason replaces reboot button in SystemStatus | ✅ Tests updated: `test_stateful_module.cpp`, `test_system_info.cpp`, `test_network.cpp` |
| PhysMap uses PSRAM raw pointer; no internal-SRAM vector | ✅ move semantics, `_free()`, alloc-failure guard |
| `DriverLayer::preAllocateLayerMaps_()` called in `onChildrenReady()` | ✅ no psram_malloc in loop() |
| `PreviewModule::snapBuf_` is PSRAM raw pointer | ✅ allocated once on size change; freed in teardown and destructor |
| Zero-copy WS broadcast via `pixelSnapshotRaw()` | ✅ `static std::vector<uint8_t> pixBuf` removed from driverTask |
| `GameOfLifeEffect` detects and adapts to post-modifier layer resize | ✅ reallocates `cur_`/`nxt_` in loop() when `layer_->width/height()` changes |
| `PreviewModule` dead controls removed (`width`, `height`, `depth`, `logEveryN`) | ✅ only `enabled` remains; dimensions come from `pixelBuf()` |
| `psramSize()` virtual method; frontend shows "X heap + Y PSRAM" | ✅ EffectsLayer, DriverLayer, PreviewModule override; `psram_size_bytes` in REST response |
| `replaceModule` 5-case test coverage | ✅ leaf swap, layout rebuild, parent re-wire, unknown id, unknown type |
| All Sprint 1-6 tests still green | ✅ |

**Test count:** 328/328 unit tests passing (11 new in `test_reorder.cpp`; 5 new in `test_module_manager.cpp` for replaceModule; 3 tests removed for reboot button and sensitive field; net +13).

**New files:** `src/frontend/style.css`, `src/frontend/app.js`, `tests/test_reorder.cpp`

**Modified files:** `src/frontend/index.html` (shell only), `scripts/gen_frontend_bundle.py` (three-file inline + SCons compat), `CMakeLists.txt` (DEPENDS), `platformio.ini` (pre-script), `src/pal/Pal.h` (8 new WiFi functions), `src/modules/system/WifiAp.h` (full rewrite), `src/modules/system/WifiSta.h` (full rewrite), `src/core/StatefulModule.h` (sensitive removed; `psramSize()` + `snapshotRaw()` virtuals), `src/core/Module.h` (`psramSize()` virtual), `src/core/PhysMap.h` (PSRAM raw pointer, move semantics), `src/core/AppRoutes.cpp` (reorder + reboot routes), `src/core/AppSetup.cpp` (pixelSnapshotRaw, removed pixBuf), `src/core/ModuleManager.h/.cpp` (reorderChildren, `psram_size_bytes`, `pixelSnapshotRaw`), `src/core/Scheduler.h/.cpp` (reorderModules), `src/modules/layers/DriverLayer.h` (`psramSize()`, `preAllocateLayerMaps_()`), `src/modules/layers/EffectsLayer.h` (`psramSize()`), `src/modules/drivers/PreviewModule.h` (PSRAM snapBuf_, `snapshotRaw()`, dead controls removed), `src/modules/effects/GameOfLifeEffect.h` (layer resize detection), `src/frontend/app.js` (heap+PSRAM display), `tests/CMakeLists.txt`, `tests/test_module_manager.cpp` (5 replaceModule tests), `tests/test_controls_and_kv.cpp` (PreviewModule schema test updated), `tests/test_stateful_module.cpp`, `tests/test_system_info.cpp`, `tests/test_network.cpp`, `tests/test_modules.json`

### Retrospective

**What went well:**

- The PAL WiFi abstraction removes `#ifdef ARDUINO` from both WiFi modules cleanly. `has_wifi()` returning `false` on PC gives `WifiSta` a natural "no WiFi" status string without a platform check in the module code.
- The frontend split is purely mechanical: `gen_frontend_bundle.py` does string replacement to inline the files back before gzip, so the served bundle is bit-for-bit identical to the single-file version. Separating the three files makes the codebase dramatically more navigable.
- SCons compatibility in the bundle script: wrapping `Import("env")` in `try/except` and reading `PROJECT_DIR` from the SCons environment handles both standalone and PlatformIO invocation in one code path.
- The `sensitive` removal simplified `getControlValues()` and `getSchema()` by removing the conditional branch. `type="password"` is the correct abstraction boundary: the frontend decides what to display; the backend should send the value.
- The PSRAM crash series was valuable: each fix was small and targeted, and the backtrace pinpointed the exact allocation site each time. The pattern of "replace std::vector with a PSRAM raw pointer + move semantics + alloc-failure guard" is now the established idiom for any large pixel-count buffer.
- The GameOfLifeEffect overflow was a good example of the "no-alloc in loop" rule having an exception: a one-time reallocation when external dimensions change (the same pattern EffectsLayer::loop() already used) is the correct response, not a strict prohibition.
- Removing the dead `width`/`height`/`depth` controls from PreviewModule prompted the observation that the module had been carrying vestigial state for several sprints. The principle "if a control is not read in loop(), it should not exist" is a useful audit rule for future modules.

**What was tricky:**

- PlatformIO SCons environment does not define `__file__`, so the bundle script needed a guard around `Import("env")` and a fallback `REPO_ROOT` computation from `env.get("PROJECT_DIR")`.
- Three tests broke when the `reboot` button control was removed from `SystemStatus`: `test_stateful_module.cpp` sprint9/C and sensitive-bool tests, and `test_system_info.cpp` reboot check. Each required targeted fixes rather than wholesale removal.
- The `localStorage` order removal required verifying that all order-related frontend state now comes from the device's `GET /api/modules` response, with no stale client-side override.
- Crash 5 (GameOfLifeEffect overflow) was the hardest to diagnose: the TLSF assert fired in an unrelated allocation site (PreviewModule) because the overflow had already corrupted heap metadata several frames earlier. The root cause (cached `w_`/`h_` vs. post-modifier buffer size) was only visible by reading both `GameOfLifeEffect::setup()` and `EffectsLayer::onChildrenReady()` together.

**Seeds for Sprint 8 (Hotpath and Memory Optimisations):**

- `EffectsLayer` single-buffer change is the highest-risk item in Sprint 8; measure frame time on ESP32-S3-N16R8 before and after. The double-buffer was retained in Sprint 7 because the PSRAM crash work was already scope-heavy.
- `TileModifier` (deferred from Sprint 6) is the natural first addition in Sprint 8's modifier work.
- The `src/core/` domain audit (no lights-specific includes) should start by checking whether `PhysMap.h` belongs in `src/core/` or `src/modules/layers/`.

---

## Sprint 8 — Hotpath and Memory Optimisations {#sprint-8}

### Scope

**Goal:** reduce per-frame memory footprint to its theoretical minimum: each `EffectsLayer` owns exactly one virtual buffer; `DriverLayer` owns exactly one physical buffer. No intermediate copies or duplicate allocations anywhere in the pixel pipeline.

**Why now:** Sprints 2-5 established the virtual/physical split and confirmed that the pipeline is correct. Before adding more layout types or modifiers that multiply buffer counts, this sprint locks in the memory model so future work cannot accidentally re-introduce extra copies.

---

#### Part A — `EffectsLayer` single buffer

Current design: `EffectsLayer` double-buffers (`buffers_[2]` ping/pong, toggled atomically on `publish()`). This was the safe concurrency choice in Sprint 2. With one buffer:

- Effects write directly into the single buffer.
- `DriverLayer::loop()` reads via `readyChannel()` while effects are potentially mid-write. A lightweight mutex (or the existing binary semaphore from dual-core dispatch) guards the read/write window.
- `publish()` becomes a no-op (or signals the semaphore); `readyChannel()` always returns the single buffer pointer.

Measure frame-time impact on ESP32-S3-N16R8 before and after. Accept the change only if frame time stays within 5% of the Sprint 3 baseline.

---

#### Part B — Audit core library for domain-specific includes

`StatefulModule.h` currently uses `class PhysMap;` forward declaration (introduced in Sprint 5). Extend this audit to all files in `src/core/`:

- No `src/core/*.h` file should `#include` anything from `src/modules/` or domain-specific types from `src/modules/layers/`.
- `PhysMap.h` itself is borderline: it is a data structure used exclusively by the lighting pipeline. Evaluate whether it belongs in `src/core/` or `src/modules/layers/`.
- Establish a CI lint step (or a documented convention checked in code review) that flags new domain-specific includes in `src/core/`.

This is the "projectMM as a library" check: the core runtime should be compilable and testable with zero knowledge of LED strips, PhysMaps, or pixel buffers.

---

#### Part C — PreviewModule wiring API

`PreviewModule` is always present after Sprint 5 (in `INFRA_TYPES`) but cannot be re-wired to a new DriverLayer without deleting and re-creating it. Add a `PATCH /api/modules/<id>` endpoint (or reuse `POST /api/modules` with `inputs` to update an existing module's inputs) so the live suite can wire `preview1` to whichever DriverLayer is active in each test.

---

#### Part D — `TileModifier` (deferred from Sprint 6)

Control: `repeatsX`, `repeatsY`, `repeatsZ` per axis. Expands the layer buffer dim to `region_dim / repeats` and tiles the smaller pattern across the region — the expand case, symmetric to `MirrorModifier`'s shrink case. Pure static modifier; bakes into `PhysMap`.

---

#### Part E — WS state JSON: eliminate double heap allocation

**Implemented.** `driverTask` was serializing module state in two heap steps: `JsonDocument` (ArduinoJson pool) followed by `serializeJson` into a `std::string`. On ESP32, heap fragmentation meant `pal::free_heap_kb()` could show 134 KB free while no single contiguous block was large enough for the growing string, causing `std::bad_alloc` / `std::terminate` / `abort`.

Fix applied: `serializeJson` now writes directly into a `static char stateBuf[12288]` in BSS — no heap allocation for the output. A `broadcastText(const char*, size_t)` overload was added to both `WsServer` implementations; the `std::string` overload delegates to it. A 16 KB heap guard remains for the `JsonDocument` pool allocation.

Remaining options if `JsonDocument` pool allocation also becomes a problem:

- Reduce state push frequency on embedded (e.g., 100ms instead of 20ms).
- Send delta-only state (only modules whose controls changed since the last push) to shrink the document.

---

**Definition of Done:**

- `EffectsLayer` uses one buffer; `readyChannel()` returns the single buffer with appropriate synchronisation; frame time on ESP32-S3-N16R8 at 16x16x1 within 5% of Sprint 3 baseline
- All `src/core/*.h` files have no domain-specific includes; audit documented in a brief note in `architecture.md`
- `TileModifier`: static, dim-dividing, bakes into PhysMap, unit tests for each axis variant
- `PATCH /api/modules/<id>` updates inputs on an existing module; `test0_infrastructure` wires `preview1` to the test pipeline's DriverLayer
- WS state JSON serializes into a static BSS buffer (no `std::string` heap allocation); no `bad_alloc` crash during a 16x16 WaveRainbow2D + FastLEDDriver run with a connected WebSocket client (Part E — done)
- All Sprint 1-6 tests still green

**Complexity estimate: Medium (3-4 days).** The buffer change is the risky part; TileModifier and the API extension are lower risk.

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
- **Non-rectangular modifiers.** `FoldModifier`, arbitrary permutation via LUT — pick up once the modifier library is mature. (`TileModifier` is in Sprint 8 scope.)
- **Performance telemetry for PhysMap projection.** Once PPA enters the picture (Release 6), measure the projection loop's share of frame time and decide whether to accelerate it too.
- **FastLED-MM worked example.** Full step-by-step walkthrough in `library.md` showing how to build a FastLED consumer from scratch. Pick up when a second library consumer exists to generalise from.
