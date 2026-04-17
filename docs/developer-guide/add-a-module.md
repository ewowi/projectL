# Developer Guide — Add a Module

> Step-by-step guide to creating a new Module in projectMM. For the architecture behind modules, see [architecture.md](architecture.md). For the full Module definition-of-done checklist, see [standards.md — Definition of Done](standards.md#definition-of-done-for-a-module).

---

## Overview

A Module is a C++ class that extends `StatefulModule` and implements three lifecycle methods: `setup()`, `loop()`, and `teardown()`. You register it once with a macro; the runtime handles instantiation, wiring, persistence, and UI.

---

## Step 1 — Create the header

Create `src/modules/MyModule.h`:

```cpp
#pragma once
#include "core/StatefulModule.h"

class MyModule : public StatefulModule {
public:
    const char* typeName() const override { return "MyModule"; }
    const char* category() const override { return "effect"; }

    void setup() override {
        addControl(speed_, "speed", "slider", 0, 255);
    }

    void loop() override {
        // hot path — no allocations, no blocking
    }

    void teardown() override {}

    void loadState(JsonObjectConst s) override {
        speed_ = s["speed"] | speed_;
    }
    void saveState(JsonObject s) const override {
        s["speed"] = speed_;
    }

private:
    uint8_t speed_ = 128;
};
```

**Rules:**
- Default constructor only — no arguments.
- All memory allocated in `setup()`, freed in `teardown()`.
- No allocations or blocking calls in `loop()`.

---

## Step 2 — Register the module

Add one line to `src/modules/ModuleRegistrations.cpp`:

```cpp
REGISTER_MODULE(MyModule)
```

This maps the type-name string `"MyModule"` to a factory function. The macro must be in `ModuleRegistrations.cpp` (compiled into the executable, not into the static library) to prevent the linker from dead-stripping it.

---

## Step 3 — Write a test

Add a test case to an existing test file (or create `tests/test_my_module.cpp`):

```cpp
#include "doctest.h"
#include "modules/MyModule.h"

TEST_CASE("MyModule — setup and teardown") {
    MyModule m;
    m.setup();
    // assert something meaningful about state
    m.teardown();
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

## Data-flow inputs (`setInput`)

If your module reads from another module (e.g. a ProducerLayer), override `setInput`:

```cpp
void setInput(const char* key, Module* src) override {
    if (strcmp(key, "layer") == 0)
        layer_ = static_cast<ProducerLayer*>(src);
}
```

Then wire it at runtime:

```sh
curl -X POST http://localhost:80/api/modules \
  -d '{"type":"MyModule","id":"my1","inputs":{"layer":"producer1"}}'
```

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
