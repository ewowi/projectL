# Release 4 — 2D Effects & Layered Composition

> **Theme:** Release 3 brought the pixel pipeline to life in 1D. Release 4 steps up to 2D: multi-dimensional layouts, 2D effects, and the real layer system — up to 4 concurrent `VirtualLayer`s blending additively, each with its own bounds and palette.

---

## Release Overview

| Gap | Addressed by |
|---|---|
| Only 1D strips; no matrix support | Sprints 1–3 (2D layouts) |
| No 2D effects; only solid/rainbow/sine from R3 | Sprints 4–5 (2D effects) |
| Single layer only — no blending | Sprints 6–7 (compositing + 4-layer cap) |
| Layers can't be bounded (e.g. "effect A on top half, B on bottom") | Sprint 8 (`startPct`/`endPct`) |
| No palette system; colors are hardcoded per effect | Sprint 9 (palettes) |
| No way to reorder / solo / mute layers from UI | Sprint 10 (per-layer UI polish) |

**Out of scope:** 3D (R5), modifiers (R5), parallel drivers (R6).

---

## Sprint 1 — 2D Layout: Panel (Serpentine) {#sprint-1}

### Scope

**Goal:** first 2D layout — a rectangular panel with serpentine wiring.

**Part A — `LayoutPanel`.** Controls: `width`, `height`, `snakeX` (bool, odd rows reverse), `snakeY` (bool, odd columns reverse). Calls `addLight(x, y, 0)` for each cell in wiring order.

**Part B — Dimensionality signal.** `VirtualLayer` exposes `dimensionality` (computed: 1D if only one axis varies, else 2D). Effects can branch on it (1D effects on a 2D layout fall back to using X axis only).

**Part C — Frontend preview.** WebGL previewer (extended from R1) renders 2D as an (X,Y) grid. Color per pixel from the live `channelsD` stream.

**Definition of Done:**

- `LayoutPanel(width=16, height=16, snakeX=true)` produces a 256-pixel mapping with correct serpentine order
- Frontend shows a 16×16 grid when connected; `SolidEffectModule(255,0,0)` lights all cells red
- Test covers four serpentine combinations (no-snake, snakeX, snakeY, both)

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 2 — 2D Layout: Multi-Panel Grid {#sprint-2}

### Scope

**Goal:** compose multiple `LayoutPanel`s into a single large virtual canvas — each panel with its own pin, its own wiring direction, its own (x,y) offset.

**Part A — `LayoutMultiPanel`.** Children are `LayoutPanel` instances. Parent resolves global (x,y) by summing the child's offset + local (x,y).

**Part B — Per-panel pin claim.** Each child panel claims its own `led_data` pin via `IoModule`. Useful for parallel output (driven properly in R6).

**Definition of Done:**

- Four 16×16 panels arranged as a 32×32 canvas
- Each panel on its own pin
- `SolidEffectModule` renders a single color across the full 32×32 — panels indistinguishable from a logical single panel

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 3 — 2D Layout: Rings and Wheel {#sprint-3}

### Scope

**Goal:** two more 2D layout shapes for common fixture geometries.

**Part A — `LayoutRings`.** Concentric rings; controls: `rings` (count), `pixelsPerRing` (array or formula). Maps (x,y) to the nearest ring+angle.

**Part B — `LayoutWheel`.** Single radial strip fanning out from center; controls: `spokes`, `pixelsPerSpoke`. Useful for clock-face or starburst fixtures.

**Definition of Done:**

- Both layouts spawnable as children of `VirtualLayer`
- Coordinate test: for a `LayoutRings` with 3 rings × 16 pixels, a virtual (x=0,y=0) write lights the innermost pixel at angle 0
- Documented in `docs/modules/layouts.md` with a diagram per layout

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 4 — 2D Effects: Noise, Ripples, Distortion {#sprint-4}

### Scope

**Goal:** first true 2D effects — not 1D stretched across Y.

**Part A — `NoiseEffect2D`.** Uses Perlin noise (FastLED `inoise8`) in (x,y,t) space. Controls: `scale` (zoom), `speed`, `palette`.

**Part B — `RipplesEffect2D`.** Radial ripples from a moving origin. Controls: `speed`, `frequency`, `decay`.

**Part C — `DistortionWaves2D`.** WLED-ported effect — interfering sine waves on both axes. Controls: `frequency_x`, `frequency_y`, `speed`.

**Definition of Done:**

- Three effects registered; each runs on a 16×16 panel
- Per-effect unit test: rendering determinism (same `tick` + same config → same pixels)
- Visual check on ESP32-S3 + 256-LED matrix: no flicker, 50 Hz sustained

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 5 — 2D Effects: Blackhole, Lissajous, Game of Life {#sprint-5}

### Scope

**Goal:** three more 2D effects that showcase different shape primitives.

**Part A — `BlackholeEffect`.** Radial inward pull with swirl; WLED-ported.

**Part B — `LissajousEffect`.** Parametric curve; controls: `freq_x`, `freq_y`, `phase`.

**Part C — `GameOfLifeEffect`.** Conway's rules; one generation per tick. Controls: `seed`, `wraparound`, `color`. Resets when the grid dies.

**Definition of Done:**

- Three effects registered and visually verified
- `GameOfLifeEffect` test: glider pattern propagates diagonally over 4 generations
- Footprint delta measured: ≤ 10 KB flash total for all three

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 6 — Layer Compositing: Additive Blend {#sprint-6}

### Scope

**Goal:** two `VirtualLayer`s running simultaneously, their outputs blended additively into `channelsD`.

**Part A — Per-layer buffer.** Each `VirtualLayer` owns a private `virtualChannels` `uint8_t[]`. Effects write here, not directly to `channelsD`.

**Part B — Composite stage.** At end of tick, `PhysicalLayer::composite()` iterates each child layer and sums RGB components (saturating at 255). Runs on Core 1 as part of the existing driver task.

**Part C — Layer opacity.** Each `VirtualLayer` has a `brightness` control (default 255). Applied before the sum — cheap crossfade between layers.

**Definition of Done:**

- Two layers: `SolidEffectModule(red)` + `SolidEffectModule(blue)` → visible magenta (yellow-green variant also asserted)
- Layer with `brightness=0` produces no contribution (verified pixel-by-pixel)
- Core 1 task timing: composite of 2 × 256 lights ≤ 100 µs (measured, logged every 10 s)

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 7 — Multi-Layer Coexistence + Fade-In {#sprint-7}

### Scope

**Goal:** raise the concurrent-layer cap to 4 and smooth new-layer activation with a 500 ms fade-in.

**Part A — 4-layer cap enforced.** `PhysicalLayer` rejects a 5th child with a clear error; UI "add layer" button grays out at the cap. Cap is a `constexpr` for easy bump in R5.

**Part B — Layer fade-in.** When a new layer is added, its `brightness` ramps from 0 → target over 500 ms (25 ticks at 50 Hz). Quadratic easing. No audible pop when an audio-reactive effect joins.

**Part C — Teardown fade-out.** Symmetric: removing a layer fades it out over 500 ms before the module is actually destroyed.

**Definition of Done:**

- 4 layers running simultaneously on 16×16 panel, each with a different effect
- Add-a-layer: brightness trace captured in a unit test shows ramp 0→target over 25 ticks
- Footprint: 4 × 256-pixel layers fit in ESP32-S3 PSRAM budget with ≥ 50% headroom

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 8 — startPct / endPct per Layer {#sprint-8}

### Scope

**Goal:** restrict a layer to a sub-range of the virtual grid — "effect A on top half, B on bottom, blended where they overlap."

**Part A — Bounding box controls.** `VirtualLayer` gains `startPct` and `endPct` (each a 3-tuple `{x,y,z}`, 0–100%). Default `{0,0,0}` and `{100,100,100}` (full canvas).

**Part B — Writes clipped to bounds.** `setPixel` checks (x,y,z) against percentages resolved to absolute indexes; out-of-bounds silently drops. No allocation in the check.

**Part C — Overlap blending.** Where two bounded layers overlap, normal additive composite applies. Where only one is in bounds, it owns the pixel. Where none are in bounds, pixel is black (passed to `LightsControlModule` to apply global color).

**Definition of Done:**

- Top-half red + bottom-half blue demo on 16×16 panel, no bleed
- Overlapping bounds produce correct additive blend at the boundary
- Bounds test: 1-pixel-thick strip (startPct.y=49, endPct.y=50) produces a single row of output

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 9 — Palette System {#sprint-9}

### Scope

**Goal:** effects stop hardcoding colors; they sample from a selectable palette.

**Part A — `PaletteModule`.** Wraps FastLED's `CRGBPalette16` (or `32`). Preset palettes: `RainbowColors`, `PartyColors`, `CloudColors`, `LavaColors`, `OceanColors`, `ForestColors`, `HeatColors`. Stored as compile-time tables (no allocation).

**Part B — Global palette.** `LightsControlModule` gains a `palette` dropdown listing all registered palettes. All effects that opt in read from this palette by default.

**Part C — Per-effect palette override.** Each effect's optional `palette` control — empty means "use global", set means "use this one." Frontend shows a small swatch strip next to the dropdown.

**Part D — Refactor R3 + R4 effects.** `RainbowEffectModule`, `NoiseEffect2D`, `RipplesEffect2D`, `BlackholeEffect` all switched to palette sampling.

**Definition of Done:**

- 7 preset palettes registered
- Changing the global palette changes all palette-driven effects immediately
- Per-effect override works: layer 1 uses lava, layer 2 uses ocean, both rendered correctly

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 10 — Per-Layer UI Polish {#sprint-10}

### Scope

**Goal:** the frontend treats layers as a first-class thing — reorder, solo, mute, rename without editing JSON.

**Part A — Drag-reorder.** Layers in the UI reorder by drag; order affects composite blend order (first-drawn becomes bottom of the stack).

**Part B — Solo / mute toggles.** Per-layer "S" and "M" buttons — classic DAW semantics. Solo hides all others; mute hides only this one.

**Part C — Rename + color tag.** Layer name is free-text (default: effect type + id). Color tag (8 preset tags) for visual grouping in long layer lists.

**Part D — Collapsed state.** Layer cards collapse to a single row showing name + tag + S/M/power. Expand-all / collapse-all buttons.

**Definition of Done:**

- Reorder → layer stack reflects new order in next tick
- Solo a layer → all others go to zero brightness without changing their configs
- 4 layers comfortably fit on a phone screen when collapsed (viewport test ≤ 400 px wide)

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Release 4 Backlog

- **Up to 16 concurrent layers.** Raised cap — revisit in R5 when modifiers arrive and each layer may carry transform state.
- **Layer groups.** Folder-like grouping for many layers. Pick up if operator UX complaints emerge around 8+ layers.
- **Bounded-layer efficient pixel iteration.** Currently every layer iterates the full canvas and clips in `setPixel`; for bounded layers we could iterate only the bounded range. Pick up if profiling shows this is hot.
- **Palette editor UI.** Edit a 16-color palette from the frontend. Pick up when demand is real — preset palettes cover 90% of use cases.
