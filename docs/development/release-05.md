# Release 5 — OTA, Platform Reach, and Library Packaging

> **Theme:** Release 5 completes what Release 4 deferred: OTA firmware update, Windows native build, PPA hardware acceleration, ESP32-P4 support, and projectMM as an importable library for FastLED and other domain consumers.

---

## Release Overview

### What was delivered in Release 4 — build on this

| Strength | Notes |
|----------|-------|
| PAL v1 | Zero `#ifdef ARDUINO` in modules; all platform calls route through `pal::` |
| PSRAM pixel buffers | Full 16×16+ grids without exhausting internal RAM |
| Dual-core dispatch | Effects on Core 0, drivers on Core 1 via binary semaphore |
| Art-Net in/out | Two-device live test passing; broadcast delivery ratio measured |
| Optional system modules | TasksModule and FileManagerModule loadable at runtime |
| Test classification | smoke / format / behavioral / integration badges in test-results.md |
| `library.json` | PlatformIO can resolve projectMM as a dependency (Sprint 3) |

### What Release 5 addresses

| Problem | Sprint |
|---------|--------|
| No OTA update path; firmware update requires USB cable | Sprint 1 (FirmwareUpdateModule) |
| Rough ideas unexplored; no ESP32-P4 support | Sprint 2 (Rough ideas + P4) |
| Software blend loop bottleneck on S3/P4 | Sprint 3 (PPA accelerated blending) |
| No Windows build or CI; macOS-only release binary | Sprint 4 (Windows build) |
| No clean library entry point; no FastLED adapter | Sprint 5 (Library packaging) |
| Tasks, files, and devices show as raw text; no table rendering | Sprint 6 (Table control type) |

---

## Sprints

| Sprint | Goal |
|--------|------|
| [Sprint 1](#sprint-1) | OTA firmware update: PAL OTA functions + FirmwareUpdateModule + file-picker UI |
| [Sprint 2](#sprint-2) | Rough ideas + ESP32-P4 target |
| [Sprint 3](#sprint-3) | PPA accelerated blending (ESP32-S3/P4) |
| [Sprint 4](#sprint-4) | Windows build + CI + release binary |
| [Sprint 5](#sprint-5) | projectMM as a domain-independent library (FastLED first use case) |
| [Sprint 6](#sprint-6) | Table control type: structured display for tasks, files, and devices |

---

## Sprint 1 — FirmwareUpdateModule (OTA) {#sprint-1}

### Scope

**Goal:** let an operator upload new firmware to an ESP32 through the web UI without a USB cable. This was Part A of Release 4 Sprint 7; it was deferred because binary HTTP upload, `Update.h`, and hardware-in-the-loop verification were not yet in place. This sprint addresses all three.

#### Why it was deferred from Release 4

The prerequisites that were missing:

1. **Binary HTTP POST.** The HTTP server (`cpp-httplib`) can handle raw body uploads, but the route handler and size limits were not wired. This is a one-time addition to the server setup.
2. **`Update.h` / ESP-IDF OTA.** The Arduino OTA API requires running on real ESP32 hardware; there is no PC equivalent. CI cannot verify OTA without a hardware-in-the-loop runner. A PC stub returning `true` lets unit tests pass, but end-to-end verification requires a physical device.
3. **File picker UI.** `<input type="file">` + XHR upload with progress events was not in the frontend. Adding it is straightforward but was not prioritised.
4. **Progress reporting.** The module needs to push upload progress (0-100%) to the frontend; WebSocket push is the natural path, but the upload handler and the WebSocket path run in different threads, requiring careful synchronisation.

Release 5 Sprint 1 addresses all four. OTA is less complex here than in Release 4 because the binary HTTP handler pattern is now better understood (see Sprint 4 Windows work which exercises multipart handling), and the WebSocket thread model is stable.

#### Part A — PAL OTA functions

Add to `src/pal/Pal.h`:

| Function | Arduino | IDF stub | PC |
|----------|---------|----------|----|
| `pal::ota_begin(size_t total)` | `Update.begin(total)` | stub returns false | stub returns true (dry-run) |
| `pal::ota_write(const uint8_t* buf, size_t len)` | `Update.write(buf, len)` | stub | memcpy to /dev/null |
| `pal::ota_end()` | `Update.end()` + `esp_restart()` | stub | stub |
| `pal::ota_error()` | `Update.getError()` as string | `""` | `""` |

All four functions follow the existing three-way platform switch in `Pal.h`. On PC, `ota_begin` / `ota_end` return true (allowing dry-run unit tests); `ota_write` silently discards bytes.

#### Part B — HTTP upload endpoint

Add `POST /api/firmware` to the server. The handler:

1. Reads `Content-Length` to call `pal::ota_begin(total)`.
2. Streams the body in chunks, calling `pal::ota_write(chunk, len)` per chunk and updating `progress_` in the module state.
3. On completion calls `pal::ota_end()`.
4. Returns `200 OK` with `{"status":"ok"}` or `{"error":"..."}`.

The handler runs in the HTTP thread (Core 0 on ESP32). It updates `progress_` atomically — `FirmwareUpdateModule::loop1s()` reads it and pushes a WebSocket update each second.

#### Part C — FirmwareUpdateModule

New module at `src/modules/system/FirmwareUpdateModule.h`:

| Control | Type | Description |
|---------|------|-------------|
| `progress` | `progress` (0-100) | Upload progress percentage |
| `status` | `display` | Current status: `idle`, `uploading`, `rebooting`, or `error: <msg>` |
| `upload_size_kb` | `display` | Total firmware size of the current/last upload (KB) |

No user-facing buttons — the upload is triggered entirely from the file picker. The module exposes state only.

#### Part D — Frontend file picker

Add to the module card rendering when `ctrl.type === 'firmware_upload'` (a new virtual control type the module advertises via a sentinel in its schema). The frontend renders:

```html
<input type="file" accept=".bin">
<button>Upload</button>
<progress value="0" max="100"></progress>
```

On button click: read the file, POST to `/api/firmware` with `Content-Type: application/octet-stream`, track `xhr.upload.onprogress`, update the progress bar. On completion, poll `GET /api/modules/<id>` until `status` changes from `uploading`.

If this virtual control type adds too much complexity to the frontend, fall back to a standalone `/update` HTML page (same approach as ESPAsyncWebServer's built-in OTA page).

#### Part E — Hardware verification

The sprint is not complete until a real ESP32 has been OTA-flashed through the UI:

1. Build firmware for `esp32s3_n16r8`, noting the firmware version.
2. Increment `APP_VERSION`, build a new `.bin`.
3. Open the web UI on the device, add `FirmwareUpdateModule`, select the `.bin` file.
4. Confirm the device reboots, `SystemStatusModule.firmware_version` shows the new version.
5. Capture the serial log showing `[pal] OTA complete` before reboot.

**Definition of Done:**

- `pal::ota_begin/write/end/error` compile on Arduino + PC (IDF stub compiles)
- `POST /api/firmware` accepts a binary stream; returns `{"status":"ok"}` on PC dry-run
- `FirmwareUpdateModule` registered, loadable, schema has `progress` + `status` controls
- Frontend renders file picker for `firmware_upload` sentinel or standalone `/update` page
- Hardware test: ESP32-S3-N16R8 OTA-flashed and rebooted; firmware version confirmed updated
- Unit test: dry-run on PC — `ota_begin(1024)` + 16 × `ota_write(64B)` + `ota_end()` returns true, no crash

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 2 — Rough Ideas + ESP32-P4 {#sprint-2}

> Moved from [Release 4 Sprint 10](release-04.md).

### Scope

**Goal:** explore two rough ideas and land ESP32-P4 as a third supported hardware target. With PAL v1 in place (R4 Sprint 1), adding P4 is mostly a CI job addition.

**Rough Idea A — Per-sprint progress indicator.** Each sprint gets a visual summary of visible (user-facing) vs. invisible (refactor/test) improvements. Evaluate whether this adds navigational value in the release docs; implement if yes.

**Rough Idea B — Per-module WebGL window.** Each module card could embed a miniature WebGL preview showing only that module's pixel output before compositing. Investigate feasibility (canvas per card vs. shared canvas with module selector); prototype if feasible.

**ESP32-P4.** Add `[env:esp32p4]` to `platformio.ini`. Key difference from S3: no onboard WiFi — `NetworkModule` shows `"not available"` rather than crashing (PAL isolates the capability check). Add `esp32p4` CI compile job.

**Definition of Done:**

- Each rough idea has a written feasibility note; at least one ships as a feature or is promoted to backlog with rationale
- `[env:esp32p4]` compiles cleanly; CI job green
- `NetworkModule` degrades gracefully on P4

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 3 — PPA Accelerated Blending {#sprint-3}

> Moved from [Release 4 Sprint 11](release-04.md).

### Scope

**Goal:** replace the software saturating-ADD blend loop in `DriverLayer` with the ESP32-S3/P4 Pixel Processing Accelerator (PPA), and lay the PAL foundation so future PPA operations (fill, SRM) follow the same pattern.

**Background (from hardware experience):** The PPA exposes three hardware operations: Fill (2D-aware DMA memset), SRM (Scale/Rotate/Mirror), and Blend (alpha-compositing). Each operation requires a registered client handle. The key performance rules are: register handles once at boot in a global and never deregister them (teardown/re-register on every frame causes measurable slowdown and potential memory fragmentation). Each FreeRTOS task should register its own client. On PC and on `esp32dev` (no PPA hardware) all calls are no-ops or software fallbacks.

**Part A — PAL PPA foundation.** Add `pal::ppa_blend_handle` and `pal::ppa_fill_handle` as process-global handles. On ESP32-S3/P4: registered with `ppa_register_client()` in `pal::init()`, never deregistered. On PC/esp32dev: empty stubs. Add `pal::ppa_blend(src_a, src_b, dst, w, h)` and `pal::ppa_fill(dst, color, w, h)` helpers that dispatch to hardware or fall back to software.

**Part B — DriverLayer uses PPA Blend.** Replace the manual saturating-ADD pixel loop in `DriverLayer::loop()` with `pal::ppa_blend()`. For more than two sources, chain calls (blend source 1+2 into a scratch buffer, then blend result with source 3, etc.). The PPA Blend operation requires source and destination pointers to be different when blending two distinct inputs; the PAL wrapper enforces this. Gate the scratch buffer allocation in `setup()` when more than one source is wired.

**Part C — Blocking vs. non-blocking strategy.** For the current dual-core model (DriverLayer on Core 1 behind a binary semaphore), use blocking PPA calls: the driver task already waits for Core 0 effects, so a synchronous blend is safe and avoids adding a second semaphore. Document the non-blocking option (queue commands, block only on the final gather) in the PAL header for future use when a dedicated PPA task is introduced.

**Definition of Done:**

- `pal::ppa_blend` and `pal::ppa_fill` compile and link on esp32s3_n16r8 and PC
- `DriverLayer` blend output is pixel-identical to the previous software loop (unit test)
- On ESP32-S3-N16R8: DriverLayer `healthReport()` reports `ppa=1`; frame time measured at 16x16x1 vs previous sprint
- Handles registered once at boot; no `ppa_unregister_client()` calls in normal operation

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 4 — Windows Build + CI + Release Binary {#sprint-4}

> Moved from [Release 4 Sprint 12](release-04.md).

### Scope

**Goal:** make projectMM build and run natively on Windows, add a Windows CI job, and publish a Windows binary alongside the macOS one on every release.

**Background.** `cpp-httplib` (HTTP server) already supports Windows via Winsock2. The two remaining POSIX blockers are `WsServer.h` (raw TCP sockets: `sys/socket.h`, `unistd.h`, `fcntl`) and `Pal.h` (UDP sockets: same headers). Both need `#ifdef _WIN32` guards that swap in `winsock2.h` equivalents. CMake already works on Windows; it just needs `ws2_32` linked on Windows.

**Part A — Winsock2 in WsServer.h.** Add `#ifdef _WIN32` guards replacing:

- `sys/socket.h` / `netinet/in.h` / `arpa/inet.h` with `winsock2.h` + `ws2tcpip.h`
- `close(fd)` with `closesocket(fd)`
- `fcntl(fd, F_SETFL, O_NONBLOCK)` with `ioctlsocket(fd, FIONBIO, &mode)`
- `recv` / `send` signatures are identical on Windows (same names, different headers)
- Call `WSAStartup` once in `WsServer::begin()` and `WSACleanup` in the destructor

**Part B — Winsock2 in Pal.h (UDP).** Same guard pattern for the PC UDP socket path: replace POSIX includes with Winsock2, `close()` with `closesocket()`, `fcntl` non-blocking with `ioctlsocket`. `WSAStartup` is called once per process so coordinate with Part A (call it in a shared PAL init helper).

**Part C — CMakeLists.txt.** Add Windows socket library link:

```cmake
if(WIN32)
    target_link_libraries(core PUBLIC ws2_32)
    target_link_libraries(projectMM PRIVATE ws2_32)
endif()
```

**Part D — Python deploy scripts.** `deploy/build.py`, `deploy/unittest.py`, and `deploy/run.py` reference binary paths without `.exe`. Add a helper to `deploy/_lib.py`:

```python
import sys
def exe(name): return name + (".exe" if sys.platform == "win32" else "")
```

Use it wherever a built binary is invoked.

**Part E — CI and release workflow.**

- Add `windows-latest` job to `ci.yml` (CMake configure, build, test) mirroring the existing macOS job.
- Add `build-pc-windows` job to `release.yml` that produces `projectMM-pc-windows.zip` (zipped `.exe`) and uploads it alongside the macOS and ESP32 artifacts.

**Definition of Done:**

- `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build` succeeds on a Windows machine or `windows-latest` CI runner
- All unit tests pass on Windows
- `projectMM.exe` starts, serves the UI on port 80, and responds to `GET /api/modules`
- CI `windows-latest` job green
- `release.yml` uploads `projectMM-pc-windows.zip` on tag push

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 5 — projectMM as a Domain-Independent Library {#sprint-5}

> Moved from [Release 4 Sprint 13](release-04.md).

### Scope

**Goal:** make projectMM importable as a PlatformIO (and CMake) library so downstream projects can add it as a dependency and get WiFi, web UI, WebSocket, system monitoring, module lifecycle, and the pixel pipeline for free, without forking the repo. The primary use case is a FastLED developer who writes one-off scripts and wants to add projectMM to get a ready-made management layer around their effects.

**Background.** `library.json` was added in R4 Sprint 3 so that PlatformIO can resolve projectMM as a library. That is a necessary first step but not sufficient: a library consumer still has no clean entry point, cannot replace the default module registrations with their own, and has no FastLED bridge to connect their existing `leds[]` arrays to the pixel pipeline. This sprint addresses all three gaps.

**Design principle.** projectMM stays domain-agnostic at the core: `Module`, `StatefulModule`, `Scheduler`, `ModuleManager`, PAL, and the pixel pipeline contain no LED-specific logic. The FastLED integration lives in a thin optional adapter layer (`src/adapters/fastled/`) that a consumer can include or ignore. The same adapter pattern applies to future domains (MIDI, servo, audio).

---

**Part A — Replaceable module registrations.**

Currently `src/modules/ModuleRegistrations.cpp` contains all `REGISTER_MODULE()` calls and is compiled into the library. A consumer who wants only their own modules would pull in all of projectMM's built-in types too, and cannot override the list without modifying the library source.

Fix: split registrations into two layers:

1. `src/core/CoreRegistrations.cpp` — registers only the infrastructure modules that are always needed: `ModuleManager`, `NetworkModule`, `SystemStatusModule`, `DeviceDiscovery`. Compiled into the `core` static library target.
2. `src/modules/ModuleRegistrations.cpp` — registers the domain modules (effects, layers, drivers). Kept as a separate compilation unit that a consumer can **replace** by providing their own `ModuleRegistrations.cpp` in their project with `srcFilter` in `library.json` or via CMake `EXCLUDE_FROM_BUILD`.

A consumer project then has:

```cpp
// my_registrations.cpp
#include "core/TypeRegistry.h"
#include "MyFastLEDEffect.h"

void registerModules() {
    REGISTER_MODULE(MyFastLEDEffect);
    // only what I need
}
```

`main.cpp` calls `registerModules()` before `embeddedSetup()`, so the registry is populated before `ModuleManager` first reads `modulemanager.json`.

---

**Part B — `FastLEDEffect` adapter base class.**

A new header `src/adapters/fastled/FastLEDEffect.h` that bridges projectMM's pixel pipeline with FastLED's `CRGB leds[]` array. Subclassing it gives the FastLED developer a familiar `draw()` method with direct `leds[]` access, while projectMM handles double-buffering, `setup()` / `teardown()`, timing, and UI controls.

```cpp
// src/adapters/fastled/FastLEDEffect.h
#pragma once
#include <FastLED.h>
#include "core/StatefulModule.h"
#include "modules/layers/EffectsLayer.h"

// Base class for FastLED effects integrated into the projectMM pipeline.
// Subclass this, implement draw(), and register with REGISTER_MODULE.
// The leds[] array is sized to match the parent EffectsLayer on setup().
template<uint16_t MAX_LEDS = 256>
class FastLEDEffect : public StatefulModule {
public:
    const char* category() const override { return "effect"; }

    void setInput(const char* key, Module* src) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<EffectsLayer*>(src);
    }

    void setup() override {
        numLeds_ = layer_ ? layer_->width() * layer_->height() * layer_->depth()
                          : MAX_LEDS;
        if (numLeds_ > MAX_LEDS) numLeds_ = MAX_LEDS;
        FastLED.clear();
    }

    void loop() override {
        if (!layer_) return;
        draw();
        Channel* ch = layer_->acquireWriteBuffer();
        for (uint16_t i = 0; i < numLeds_; ++i) {
            ch->pixels[i].r = leds[i].r;
            ch->pixels[i].g = leds[i].g;
            ch->pixels[i].b = leds[i].b;
        }
    }

    void teardown() override { numLeds_ = 0; }

protected:
    virtual void draw() = 0;

    CRGB      leds[MAX_LEDS];
    uint16_t  numLeds_ = 0;

private:
    EffectsLayer* layer_ = nullptr;
};
```

Key decisions:
- `MAX_LEDS` template parameter keeps the `leds[]` array on the stack (no heap allocation in `loop()`).
- The copy from `leds[]` to the pixel buffer happens once per `loop()` call (after `draw()` returns).
- `EffectsLayer::publish()` is called by `EffectsLayer::runLoop()` after all children finish — the adapter does not call it directly.

---

**Part C — Example project: `examples/fastled_rainbow/`.**

A minimal self-contained PlatformIO project demonstrating the full integration:

```
examples/fastled_rainbow/
  platformio.ini        — depends on projectMM (local path or registry) + FastLED
  src/
    main.cpp            — calls embeddedSetup() / embeddedLoop(); no other setup
    MyRainbowEffect.h   — subclasses FastLEDEffect, implements draw() with fill_rainbow
    ModuleRegistrations.cpp  — registers only MyRainbowEffect + infrastructure
    modulemanager.json  — pre-wired pipeline
```

---

**Part D — `library.json` and `CMakeLists.txt` library target.**

Extend `library.json` to expose only the public headers (no `src/main.cpp`, no `src/modules/ModuleRegistrations.cpp`):

```json
{
  "name": "projectMM",
  "version": "1.3.0",
  "frameworks": "arduino",
  "platforms": "espressif32",
  "build": {
    "srcDir": "src",
    "srcFilter": ["+<**/*>", "-<main.cpp>", "-<modules/ModuleRegistrations.cpp>"]
  },
  "dependencies": {
    "bblanchon/ArduinoJson": "^7",
    "ESP32Async/ESPAsyncWebServer": "3.10.3"
  }
}
```

For CMake (PC / Raspberry Pi): add a `projectMMLib` CMake target that excludes `ModuleRegistrations.cpp` and `main.cpp`.

---

**Part E — Documentation.**

Update `docs/developer-guide/library.md`:

- Step-by-step guide: add the dependency, write a `ModuleRegistrations.cpp`, write an effect, wire a pipeline.
- FastLED quick-start: reproduce the `examples/fastled_rainbow/` walkthrough.
- Domain-independence note: the adapter pattern (`src/adapters/`) is how any third-party library plugs in.
- API stability policy: `src/core/` headers are the stable public API.

---

**Definition of Done:**

- `library.json` excludes `ModuleRegistrations.cpp`; a consumer project that provides its own compiles without duplicate-symbol errors
- `FastLEDEffect<N>` base class header-only, no FastLED-specific code in `src/core/`
- `examples/fastled_rainbow/` builds cleanly on `esp32dev` with `pio run`
- FastLED rainbow effect runs end-to-end on hardware: pixels visible in the web UI preview
- `docs/developer-guide/library.md` covers all four steps
- No changes to any existing tests; new integration test verifies `FastLEDEffect` copy loop is correct

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Sprint 6 — Table Control Type {#sprint-6}

### Scope

**Goal:** replace the flat-string display in `TasksModule`, `FileManagerModule`, and `DeviceDiscoveryModule` with a proper HTML table rendered by the frontend. Currently all three write a newline-separated formatted string into a `display` control, which the UI renders as a single text block. Users cannot scan columns, sort rows, or distinguish fields at a glance.

#### Why a new control type rather than a frontend workaround

Parsing a display string client-side (splitting on `\n` and whitespace) is fragile and ties the frontend to the exact output format of the PAL functions. A dedicated `"table"` control type keeps the schema clean: the module declares column names and the frontend owns all rendering decisions (alignment, sorting, row highlighting).

---

#### Part A — `"table"` control type in the frontend

Add a new branch to `buildControl()` in `src/frontend/index.html`:

```js
} else if (ctrl.type === 'table') {
    const tbl = document.createElement('table');
    tbl.className = 'ctrl-table';
    tbl.dataset.mid = moduleId;
    tbl.dataset.key = ctrl.key;
    // ctrl.value is a JSON array-of-arrays: first row is headers.
    const rows = JSON.parse(ctrl.value || '[]');
    if (rows.length > 0) {
        const head = tbl.createTHead();
        const hr = head.insertRow();
        for (const h of rows[0]) { const th = document.createElement('th'); th.textContent = h; hr.appendChild(th); }
        const body = tbl.createTBody();
        for (let i = 1; i < rows.length; i++) {
            const tr = body.insertRow();
            for (const cell of rows[i]) { const td = tr.insertCell(); td.textContent = cell; }
        }
    }
    row.appendChild(tbl);
}
```

WebSocket updates for table controls: the existing `applyUpdate()` path reads `ctrl.value` — re-parse and re-render the table in place by replacing `tbl.innerHTML`.

Add minimal CSS for `.ctrl-table`: `border-collapse: collapse`, alternating row background, monospace font for the task/file data.

---

#### Part B — `addTableControl()` in `StatefulModule`

Add an overload that stores a JSON array-of-arrays in a `char[]` buffer:

```cpp
// buf must remain valid for the module's lifetime (member variable).
// maxLen is the buffer capacity including the null terminator.
// Schema emits type:"table"; value is a JSON string: [["col1","col2"],[row...],...]
void addControl(char* buf, size_t maxLen, const char* key, const char* uiType);
```

This already exists as the `EditStr` overload (`"text"` / `"password"` types); `"table"` reuses the same `CtrlType::EditStr` storage path but is treated as read-only in `setControl()` (table values are not writable from outside). No new `CtrlType` is needed — the `uiType` string `"table"` is sufficient for the frontend to distinguish it.

---

#### Part C — Update `TasksModule`

Replace the flat `task_list_` char buffer with a JSON-formatted version. `task_list()` still writes the raw string internally; `TasksModule::loop1s()` parses it into JSON:

```cpp
// loop1s() fragment
char raw[1024];
pal::task_list(raw, sizeof(raw));
// Parse raw lines into JSON array-of-arrays
JsonDocument doc;
JsonArray arr = doc.to<JsonArray>();
arr.add(JsonArray{});  // header row
arr[0].add("Name"); arr[0].add("Core"); arr[0].add("Pri"); arr[0].add("Stack");
// ... split raw on '\n', split each line on whitespace, append rows
serializeJson(doc, taskTable_, sizeof(taskTable_));
```

Control registration changes from `addControl(taskList_, "tasks", "display")` to `addControl(taskTable_, sizeof(taskTable_), "tasks", "table")`. The `task_count_` display control remains unchanged.

---

#### Part D — Update `FileManagerModule`

Same treatment: `loop1s()` parses the `fs_list()` output into JSON rows with columns `["Filename", "Size"]`, stores in a `char[]` buffer, registered as `"table"`. The `filename` text input and `delete` button are unaffected.

---

#### Part E — Update `DeviceDiscoveryModule`

`DeviceDiscoveryModule` currently exposes discovered peers as a display string (or similar flat control). Switch it to a `"table"` control with columns `["Name", "IP", "MAC", "Version"]`, populated from the discovery result list in `loop1s()`.

---

**Definition of Done:**

- `buildControl()` handles `type === 'table'`; renders an HTML table with header row
- WebSocket updates re-render the table in place without full page reload
- `TasksModule` `tasks` control is `"table"` type; columns: Name, Core, Pri, Stack
- `FileManagerModule` `files` control is `"table"` type; columns: Filename, Size
- `DeviceDiscoveryModule` peer list is `"table"` type; columns: Name, IP, MAC, Version
- All three modules still pass their existing tests (format tests updated for new type)
- One new behavioral test per module: verifies JSON array structure in the table control value

### Result

*To be completed after implementation.*

### Retrospective

*To be completed after implementation.*

---

## Release 5 Backlog

- **PPA SRM (Scale/Rotate/Mirror).** Hardware-accelerated transform for EffectsLayer outputs. Pick up after Sprint 3 PPA foundation lands.
- **PPA dual-task post-processing.** Dedicated PPA core for frame post-processing. Requires Sprint 3 and dual-core concurrency analysis.
- **JPEG decoder handle.** Register `esp_jpeg_decode_one_picture` at boot (same pattern as PPA handles). Prerequisite for image-loading effects.
- **Palette system.** `PaletteModule` with 7 FastLED presets. Pick up alongside modifiers.
