#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <ArduinoJson.h>
#include "StatefulModule.h"

class Scheduler;

// ModuleManager — creates, wires, and owns all application modules.
//
// Reads a JSON config file (modules.json) to instantiate modules via TypeRegistry,
// configure them with props, wire data-flow inputs, load persistent state, and
// register them with the Scheduler — all in setup().
//
// Ownership: ModuleManager holds unique_ptrs to all modules it creates.
// On teardown() it saves persistent state but keeps modules alive so the
// Scheduler can call teardown() on each module in order.
// owned_ is cleared at the START of the next setup() call.
//
// See docs/modules/index.md#adding-a-module for the module contract.
class ModuleManager {
public:
    explicit ModuleManager(Scheduler& scheduler,
                           const char* configPath = "modules.json");

    // Load/reload config: clear previous owned modules, create new ones from
    // configPath, wire inputs, load state, then register with scheduler.
    // Prerequisite: scheduler.teardown() must have been called if this is a reload.
    void setup();

    // Save persistent state (state/<id>.json) for all owned modules.
    // Safe to call at any time — used by teardown() and also called at the end
    // of setup() on platforms where teardown() is never reached (e.g. Arduino).
    void saveAllState();

    // Save persistent state then keep modules alive for Scheduler teardown.
    // Does NOT clear owned_ — modules must outlive the Scheduler's teardown().
    void teardown();

    // Look up a module by id. Returns nullptr if not found.
    // Useful for one-off runtime tweaks that should not be persisted to state.
    StatefulModule* findById(const std::string& id) const;

    // REST API — called from the HTTP server handler threads.

    // Serialise all module schemas into a JSON array (each entry includes "id").
    // Thread-safe: reads only immutable schema data and live field values.
    void getModulesJson(JsonArray out) const;

    // Serialise live state (control values + scheduler timings) for all modules.
    // Used by the WebSocket broadcast path after each scheduler tick.
    // Each entry: { "id", "controls": {key:value,...}, "timing": {avgMs,minMs,maxMs,fps} }
    void getStateJson(JsonArray out) const;

    // Pack the pixel output of module `id` into buf via StatefulModule::snapshot().
    // Returns false if the module is not found or has no pixel output.
    bool pixelSnapshot(const std::string& id, std::vector<uint8_t>& buf) const;

    // Apply a control update received via REST POST. Marks the module dirty so
    // the next flushIfDirty() call persists the change to state/<id>.json.
    // Returns true if the module id and key were both found.
    bool setModuleControl(const char* id, const char* key, JsonVariantConst value);

    // Call once per scheduler tick (from main loop). Flushes dirty module state
    // to disk after the debounce window (debounceMs_) has elapsed since the last
    // setModuleControl() call.
    void flushIfDirty();

    // Override the debounce window (default 2000 ms). Pass 0 in tests to get
    // immediate flushes without sleeping.
    void setDebounceMs(uint32_t ms) { debounceMs_ = ms; }

private:
    struct Entry {
        std::string id;
        std::unique_ptr<StatefulModule> module;
        uint8_t core = 1;  // CPU affinity from modules.json "core" field; stored, not yet dispatched
    };

    Scheduler&         scheduler_;
    const char*        configPath_;
    std::vector<Entry> owned_;

    // Mutex guarding concurrent access to control values.
    // Held by: setModuleControl() (HTTP handler thread) during writes.
    // Held by: getStateJson() / getModulesJson() (HTTP or WS thread) during reads.
    // Not held by the scheduler hot path — individual float reads are benign races
    // on aligned addresses, and avoiding the lock keeps loop() cost near zero.
    mutable std::mutex controlMutex_;

    // Debounce window in ms. Default 2000 ms limits flash writes to ≤1 per 2 s
    // regardless of how fast the UI sends control updates.
    uint32_t              debounceMs_ = 2000;

    // Debounce state: atomic so the HTTP thread and the scheduler loop can
    // read/write without holding controlMutex_ in the hot path.
    std::atomic<bool>     dirty_{false};
    std::atomic<uint32_t> dirtyAtMs_{0};

    static uint32_t nowMs();   // platform-abstracted millisecond counter
};
