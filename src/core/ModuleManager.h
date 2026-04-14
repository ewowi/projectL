#pragma once
#include <memory>
#include <string>
#include <vector>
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

private:
    struct Entry {
        std::string id;
        std::unique_ptr<StatefulModule> module;
    };

    Scheduler&         scheduler_;
    const char*        configPath_;
    std::vector<Entry> owned_;

    StatefulModule* findById(const std::string& id) const;
};
