# Release 8: Dynamic Controls and UI Adaptability

> **Theme:** Release 8 adds dynamic control schemas (the ability to rebuild a module's control set at runtime based on the current value of other controls) so the UI can show only the parameters that are relevant for the active configuration.

---

## Release Overview

### What was delivered in Release 7 (build on this)

| Strength | Notes |
|----------|-------|
| OTA firmware update | `FirmwareUpdateModule`: file upload + GitHub releases tab; `POST /api/firmware` |
| CI release pipeline | Tagged releases + nightly pre-release with firmware assets on GitHub |
| Windows support | Native `.exe` build; `projectMM-pc-windows.zip` in CI artifacts |
| Scenario baselines | Hardware `--update-baseline` run; `"extends"` inheritance; wired into `all.py` |
| Static RAM hardening | Per-device `LOG_RING_SIZE`; WiFi buffer tuning; dual `check_alloc` guard |
| Log frontend panel | WS push of ring buffer entries; collapsible log UI |

### What Release 8 addresses

| Problem | Sprint |
|---------|--------|
| Control schema is fixed at `setup()` time; irrelevant parameters always visible regardless of selected type | Sprint 1 (Dynamic controls: `clearControls()`, `rebuildControls()`, early WS flush), complete |

---

## Sprints

| Sprint | Goal |
|--------|------|
| [Sprint 1](#sprint-1) | Dynamic controls: `clearControls()`, `rebuildControls()` virtual, early WS schema flush |

---

## Sprint 1: Dynamic Controls {#sprint-1}

> **Scope:** Allow a module to rebuild its control schema at runtime in response to a control value change. The primary use case: a `type` selector control switches between effect variants, and only the parameters relevant to the active type are shown. The control set is rebuilt without a full module restart.

### Motivation

Today, `addControl()` is called once in `setup()` and the schema is fixed for the lifetime of the module. A module that supports multiple effect types must expose all parameters for all types simultaneously, cluttering the UI and confusing operators. The fix: make the schema a function of the control values, rebuilt on demand.

### Design

**`clearControls(system = false)`**

Added to `StatefulModule`. Iterates the registered `controls_[]` descriptors and removes all entries that are not marked `system`. Before removing each descriptor, writes the current value of the backing variable back into the `pendingProps_` stash (keyed by control name). This means a subsequent `addControl(var, key, ...)` call for the same key restores the last operator-set value automatically — values are preserved across rebuilds even when the control temporarily disappears.

System controls (`enabled`) are marked at registration time with a `system` flag in `ControlDescriptor`. `clearControls()` skips them unconditionally.

**`rebuildControls()` virtual**

New virtual method on `StatefulModule`; default implementation is a no-op (all existing modules continue to work unchanged). Modules that want dynamic controls override it:

```cpp
void rebuildControls() override {
    clearControls();
    addControl(type_, "type", "select", {"Ripples", "Lines", "Sine"});
    if (type_ == EffectType::Ripples) {
        addControl(speed_,  "speed",  "slider", 0.1f, 10.0f);
        addControl(radius_, "radius", "slider", 1.0f, 50.0f);
    } else if (type_ == EffectType::Lines) {
        addControl(speed_,  "speed",  "slider", 0.1f, 10.0f);
        addControl(count_,  "count",  "slider", 1,    20);
    }
}

void setup() override {
    rebuildControls();   // replaces direct addControl() calls
}

void onUpdate(const char* key) override {
    if (strcmp(key, "type") == 0) rebuildControls();
}
```

Modules that do not need dynamic controls keep calling `addControl()` directly in `setup()` — no migration required.

**Early WS schema flush**

After `rebuildControls()` finishes, the UI must reflect the new schema immediately rather than waiting up to 1 s for the next periodic push. Implementation: `clearControls()` sets a `schemaDirty_` flag on `StatefulModule`. The main loop checks `schemaDirty_` across all modules and, if set, sends a `{"t":"schema","modules":[...]}` WS push using `getModulesJson()` (full schema including control types, options, min/max, and current values) and clears the flag. On a clean tick, the periodic 200 ms push uses `getStateJson()` (flat key/value state) as before. Natural debounce: a burst of `rebuildControls()` calls within one tick produces exactly one push.

A dedicated `{"t":"schema"}` message type is required because `getStateJson()` sends only flat `{key:value}` pairs; `handleStateUpdate()` in the frontend updates existing DOM elements but cannot add or remove controls. When `rebuildControls()` changes the control set, the frontend must call `render()` to rebuild the card from scratch.

**State persistence interaction**

`saveState()` and `loadState()` iterate the registered descriptors. After a rebuild, only the currently registered controls are persisted — parameters for inactive types are not written to the state file. On the next load, `pendingProps_` carries any previously saved values; `addControl()` applies them if the key matches a registered control after `rebuildControls()` runs. A `type` control persisted in state is applied before `rebuildControls()` is called (via the existing `addControl` stash mechanism), so the correct variant's parameters are registered and restored on first boot.

### Sprint 1 Scope Definition of Done

- `ControlDescriptor` gains `bool system` field; `StatefulModule::runSetup()` sets it when registering `enabled`
- `clearControls()` removes non-system descriptors; saves current values to `pendingProps_` stash before removal
- `rebuildControls()` virtual added to `StatefulModule`; default is no-op; existing modules compile and behave identically
- `schemaDirty_` flag set by `clearControls()`; main loop early-flush path clears it and sends a `{"t":"schema","modules":[...]}` WS push
- Reference implementation: one new module (e.g. `MultiEffectModule` or adapted existing effect) demonstrating type selector + conditional parameters
- Unit tests: rebuild preserves values of re-registered controls; rebuild discards values of removed controls; system controls survive `clearControls()`; `schemaDirty_` triggers exactly one early flush per rebuild burst
- Frontend: `{"t":"schema"}` handler added; calls `render(msg.modules)` to rebuild all cards from the full schema
- All prior unit tests still green

**Complexity estimate: Low-Medium (2/5).** The stash mechanism already exists; `clearControls()` is a small loop; the early flush reuses the existing push path. The trickiest part is the state-persistence ordering (type value applied before rebuild runs).

---

### Result

| Metric | Value |
|--------|-------|
| Unit tests | 399/399 pass (8 new tests added) |
| PC build | Clean (0 warnings) |
| ESP32dev build | Clean (0 warnings); BSS 16.3% (53 KB, down from 21.3% / 70 KB after static wsBuf removed) |
| ESP32s3 build | Clean (0 warnings) |
| Live tests (PC) | 15/15 all passing |
| Live tests (MM-70BC) | 15/15 all passing |
| Live tests (MM-C1BC) | 12/15 (hardware capacity limits: 64x64 OOM, fps below 1000 on 16x16, 4-layer OOM on classic ESP32) |

### Definition of Done

- `ControlDescriptor` gains `bool system = false` field; `runSetup()` sets it after registering `enabled` — **done**
- `clearControls()` preserves system controls, saves non-system values to `pendingProps_` stash, sets `schemaDirty_` when controls are actually removed — **done**
- `rebuildControls()` virtual added to `StatefulModuleBase`; default is no-op; all existing modules compile and behave identically — **done**
- `schemaDirty_` flag; `ModuleManager::hasSchemaDirty()` / `clearSchemaDirty()`; WS broadcast loop in `main.cpp` and `AppSetup.cpp` sends `{"t":"schema","modules":[...]}` on dirty tick, `getStateJson()` array on periodic tick — **done**
- Reference implementation: `SineEffectModule` adapted with `type` selector (Sine / Ripples), `rebuildControls()`, and `onUpdate("type")` — **done**
- Unit tests: rebuild preserves values of re-registered controls; rebuild does not affect unrelated fields; system controls survive `clearControls()`; `schemaDirty_` set/cleared correctly; burst produces exactly one flag — **done (7 new test cases)**
- Frontend: `{"t":"schema"}` message type handler added to `app.js`; calls `render(msg.modules)` to rebuild all cards — **done**
- All prior unit tests still green — **399/399**
- Static `wsBuf[16384]` removed from `AppSetup.cpp`; both WS push branches now allocate on demand via `heap_caps_malloc` / `heap_caps_free` — **done**
- `pal::net_early_init()` calls `Network.begin()` before `scheduler.setup()` to guarantee the TCP/IP stack is ready before any module opens sockets — **done**
- `DeviceDiscovery::setup()` guards `broadcastPresence_()` behind `sock_ >= 0`; `loop()` retries `udp_bind()` when `sock_ < 0` — **done**

### Retrospective

**What went well:**

- The `pendingProps_` stash already existed and worked without modification — `clearControls()` just needed to write into it before removing each descriptor.
- The `runSetup()` full-wipe / `clearControls()` mid-lifecycle split was clean once the two call sites were separated. Inlining the wipe in `runSetup()` was the right call.
- Adapting `SineEffectModule` rather than writing a new module gave immediate test coverage for a real effect and kept the scope small.
- The `schemaDirty_` "only set when controls are actually removed" rule surfaced naturally from a failing test: first-call-from-setup had no prior controls, so the flag should not fire on initial build.

**What was tricky:**

- The `schemaDirty_` flag initially fired on the first `rebuildControls()` call from `setup()` (because `clearControls()` always set it). The fix — only set the flag when `controlCount_ > kept` — is semantically correct (no prior schema means no schema change) and made the test clean.
- The `kTypes` / `kWaveforms` static constexpr arrays required the `kTypeCount` companion so `addControl(uint8_t&, key, const char* const*, count)` received a correct count without magic numbers.
- `hasSchemaDirty()` and `clearSchemaDirty()` iterated `owned_` without holding `controlMutex_`. On PC (multi-threaded HTTP server running at 400K+ fps), this created a data race with concurrent `removeModule()` calls that modify `owned_` under the mutex. The server crashed intermittently mid-scenario after the WS client connected. Fix: add `std::lock_guard<std::mutex> lk(controlMutex_)` to both functions, matching the lock discipline used by `getStateJson()` and every other `owned_` iterator.
- The Design section claimed "no new WS message type is needed" — this was wrong. `getStateJson()` sends only flat `{key:value}` pairs; `handleStateUpdate()` in the frontend updates existing DOM elements by key lookup and cannot add or remove controls. When `rebuildControls()` changes the control set, a full schema push is required so the frontend can call `render()` and rebuild the card. The fix: a dedicated `{"t":"schema","modules":[...]}` message type using `getModulesJson()` output; the frontend dispatches on `msg.t === "schema"` and calls `render(msg.modules)`.
- The `schemaDirty` push path in `driverTask` (added for R8S1) used `std::string buf; serializeJson(doc, buf)`. After several scenario runs, internal SRAM fragments enough that `std::string`'s internal `new` throws `std::bad_alloc`; since FreeRTOS tasks do not catch C++ exceptions, `std::terminate()` fires, the device reboots, and all subsequent scenario connections fail with "Host is down". The `free_heap_kb() > 16.0f` guard only checks total free SRAM, not largest contiguous block, so it does not protect against fragmentation. Fix: `heap_caps_malloc(n + 1, MALLOC_CAP_INTERNAL)` returns `nullptr` on failure (no throw) — skip the push gracefully instead of crashing.
- Removing `static char wsBuf[16384]` (a 16 KB BSS allocation that was redundant, since `broadcastText` already heap-allocates the WS frame) shifted the BSS layout enough to make a pre-existing race in `DeviceDiscovery::setup()` consistent: `WiFiUDP::begin()` called before `esp_netif_init()` had run asserted on a null queue in `xQueueSemaphoreTake`. Fix: `pal::net_early_init()` calls `Network.begin()` before `scheduler.setup()`, guaranteeing the TCP/IP stack is ready before any module's `setup()` opens a socket; `DeviceDiscovery::setup()` guards `broadcastPresence_()` behind `sock_ >= 0` and retries `udp_bind()` in `loop()`.

**Seeds for Sprint 2:**

- `RipplesEffectModule` still exists as a standalone module — now that `SineEffectModule` embeds the same rendering, consider whether `RipplesEffectModule` should be retired or kept as an independent module for pipelines that want only ripples.
- The `clearControls()` / `rebuildControls()` pattern is now proven. Other modules with mode-dependent parameters (e.g. layout type selectors) can adopt it when operators report UI clutter.
- `hasSchemaDirty()` scans all modules every tick — acceptable at current module counts but could be replaced with a push-down flag in `ModuleManager` if profiling shows it in the hot path.
- The `heap_caps_malloc` / `heap_caps_free` pattern for FreeRTOS-safe heap allocation is now established. Any future `driverTask` or `effectsTask` code that serialises JSON should follow this pattern rather than using `std::string`.

---

## Release 8 Backlog

All items consolidated into the [cross-release backlog](index.md#backlog).
