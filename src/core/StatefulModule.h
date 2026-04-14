#pragma once
#include "Module.h"
#include <ArduinoJson.h>

// StatefulModule — extends Module with JSON-driven configuration and persistence.
//
// setProps()    called with construction-time props from modules.json "props" object,
//               before setup(). Modules set their initial parameters here.
// setInput()    called to wire a named data-flow input to another module,
//               before setup(). 'key' matches an entry in modules.json "inputs".
// loadState()   called with saved controls from state/<id>.json, before setup().
// saveState()   called by ModuleManager on teardown to persist controls.
//
// All four have default no-op implementations; modules opt in selectively.
// See docs/design.md#module-lifecycle for rationale.
class StatefulModule : public Module {
public:
    // Called with construction-time props (from modules.json "props" object).
    virtual void setProps(JsonObjectConst /*props*/) {}

    // Called to wire a named data-flow input to another module.
    // 'key' matches an entry in modules.json "inputs"; 'source' is the resolved module.
    virtual void setInput(const char* /*key*/, Module* /*source*/) {}

    // Load saved controls from persistent state (state/<id>.json).
    virtual void loadState(JsonObjectConst /*state*/) {}

    // Save current controls to persistent state.
    virtual void saveState(JsonObject /*state*/) const {}
};
