# Developer Guide — Add a Module

> Step-by-step guide to creating a new Module in projectMM. For the architecture behind modules, see [architecture.md](architecture.md). For the full Module definition-of-done checklist, see [standards.md — Definition of Done](standards.md#definition-of-done-for-a-module).

---

## Minimal interface

A module must implement exactly **two** methods: `name()` and `loop()`. Everything else is opt-in.

```cpp
#pragma once
#include "core/StatefulModule.h"

class MyModule : public StatefulModule {
public:
    const char* name()     const override { return "MyModule"; }
    const char* category() const override { return "effect"; }
    void loop() override {
        // hot path — no allocations, no blocking
    }
};
```

Register it, build, and it is usable at runtime. `setup()` and `teardown()` default to no-ops; override them only when the module allocates resources.

> **category()** should be one of `"effect"`, `"modifier"`, `"layout"`, `"driver"`, `"layer"`, `"system"`. It controls the UI group and the folder where the header lives (see [Step 1](#step-1--create-the-header)).

---

## Full pattern — controls, state, and inputs

Most modules also manage controls and persistence:

```cpp
#pragma once
#include "core/StatefulModule.h"

class MyModule : public StatefulModule {
public:
    const char* name()     const override { return "MyModule"; }
    const char* category() const override { return "effect"; }

    // Called with props from modulemanager.json before setup().
    void setProps(JsonObjectConst p) override {
        speed_ = p["speed"] | speed_;
    }

    // Called to wire data-flow inputs (e.g. a ProducerLayer).
    void setInput(const char* key, Module* src) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<ProducerLayer*>(src);
    }

    void setup() override {
        clearControls();  // required when setup() may be called more than once (hot-reload)
        addControl(speed_, "speed", "slider", 0, 255);
    }

    void loop() override {
        // hot path — no allocations, no blocking
    }

    void teardown() override {
        layer_ = nullptr;
    }

    void loadState(JsonObjectConst s) override { speed_ = s["speed"] | speed_; }
    void saveState(JsonObject s)  const override { s["speed"] = speed_; }

    size_t classSize() const override { return sizeof(*this); }

private:
    ProducerLayer* layer_ = nullptr;
    uint8_t speed_ = 128;
};
```

**Rules:**
- Default constructor only — no arguments. Config arrives via `setProps()` / `setInput()`.
- All memory allocated in `setup()`, freed in `teardown()`.
- No allocations or blocking calls in `loop()`.
- Call `clearControls()` at the start of `setup()` to support hot-reload.

---

## Optional metadata

Override these to enable UI filtering and future dimension validation:

```cpp
const char* tags() const override { return "🌊🆕"; }  // emoji shown in the add-module picker
uint8_t     dim()  const override { return DIM_3D; }   // DIM_ANY, DIM_1D, DIM_2D, DIM_3D
```

---

## Step 1 — Create the header

Place the header in the subfolder matching its category:

| category | folder |
|---|---|
| `"effect"` | `src/modules/effects/` |
| `"modifier"` | `src/modules/modifiers/` |
| `"layout"` | `src/modules/layers/` |
| `"driver"` | `src/modules/drivers/` |
| `"system"` | `src/modules/system/` |

Create `src/modules/effects/MyModule.h` with the pattern above.

---

## Step 2 — Register the module

Add one line to `src/modules/ModuleRegistrations.cpp`:

```cpp
#include "modules/effects/MyModule.h"
// ...
REGISTER_MODULE(MyModule)
```

The macro maps the string `"MyModule"` to a factory. It must be in `ModuleRegistrations.cpp` (compiled into the executable, not the static library) to prevent the linker from dead-stripping it.

---

## Step 3 — Write a test

```cpp
#include "doctest.h"
#include "modules/effects/MyModule.h"

TEST_CASE("MyModule — loop runs without crash") {
    MyModule m;
    m.runSetup();
    m.runLoop();
    m.runTeardown();
}
```

Run with `build/pc/tests/tests`. See [build.md](build.md) for build instructions.

---

## Step 4 — Add a doc page

Create `docs/modules/my-module.md` with at minimum:

- What the module does
- Its controls (name, type, range, default)
- Any platform constraints or known limitations

Register it in `mkdocs.yml` under `Modules`.

---

## Step 5 — Add at runtime

After building and running:

```sh
curl -X POST http://localhost:80/api/modules \
  -H 'Content-Type: application/json' \
  -d '{"type":"MyModule","id":"my1","props":{}}'
```

Or use the **+** button in the frontend UI. The module appears immediately and its state is persisted to `state/my1.json`.

---

## `setProps` for construction-time parameters

Props are set before `setup()` and are not user-editable. Use them for fixed parameters like buffer dimensions:

```cpp
void setProps(JsonObjectConst p) override {
    width_  = p["width"]  | width_;
    height_ = p["height"] | height_;
}
```

Props are stored in `state/modulemanager.json` and restored on every boot.

---

## `setInput` for data-flow wiring

If your module reads from another module (e.g. a `ProducerLayer`), override `setInput`:

```cpp
void setInput(const char* key, Module* src) override {
    if (strcmp(key, "layer") == 0)
        layer_ = static_cast<ProducerLayer*>(src);
}
```

Wire it at add-time:

```sh
curl -X POST http://localhost:80/api/modules \
  -d '{"type":"MyModule","id":"my1","inputs":{"layer":"producer1"}}'
```
