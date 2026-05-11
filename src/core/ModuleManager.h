#pragma once
#include <ArduinoJson.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "StatefulModule.h"
#include "TypeRegistry.h"

class Scheduler;

// ModuleManager — creates, wires, and owns all application modules.
//
// Inherits StatefulModuleBase so it appears in the REST API schema and its module
// list is persisted as state/modulemanager.json.  This embodies the
// "everything is a module" principle: ModuleManager is itself queryable and
// controllable through the same interface as any other module.
//
// Bootstrapping: main.cpp constructs it directly and calls setup() — it is
// NOT registered with the Scheduler (loop() is a no-op).
//
// Config loading priority:
//   1. state/modulemanager.json  — written by saveState(); created after first run
//   2. modules.json              — legacy / seed config read on first boot
//
// Ownership: ModuleManager holds unique_ptrs to all modules it creates.
// On teardown() it saves persistent state but keeps modules alive so the
// Scheduler can call teardown() on each module in order.
// owned_ is cleared at the START of the next setup() call.
//
// See docs/design.md#module-hierarchy-and-master-detail.
// Result codes for removeModule() — distinguishes the four failure modes so
// REST callers can return appropriate HTTP status codes.
enum class RemoveResult { Ok, NotFound, HasChildren };

class ModuleManager : public StatefulModule<ModuleManager> {
 public:
  // Fixed module instance id (used in REST API and state file name).
  static constexpr const char* kId = "modulemanager";

  explicit ModuleManager(Scheduler& scheduler);

  // --- StatefulModuleBase / Module interface ------------------------------------

  const char* name() const override { return "ModuleManager"; }
  // ModuleManager hides itself from REST API listings — its controls are
  // internal bookkeeping, not user-facing module configuration.
  bool isVisible() const override { return false; }
  // ModuleManager is not in the Scheduler hot path; loop() is a no-op.
  void loop() override {}

  // setup(): register controls, then load and instantiate all child modules.
  // Prerequisite: scheduler.teardown() must have been called if this is a reload.
  void setup() override;
  void teardown() override;

  // Save module list to the JsonObject (written to state/modulemanager.json).
  // Format: { "modules": [ {id, type, props, inputs, core}, ... ] }
  void saveState(JsonObject state) const override;

  // Load module list from a previously saved state object.
  // Called during setup() after the state file is found.
  void loadState(JsonObjectConst state) override;

  // Health: reports owned module count.
  void healthReport(char* buf, size_t len) const override;

  // --- Child-module lifecycle -----------------------------------------------

  // Save persistent state (state/<id>.json) for all owned modules, then
  // write state/modulemanager.json with the current module list.
  void saveAllState();

  // --- Runtime add / remove -------------------------------------------------

  // Add a new module at runtime. Wires inputs against the current module set,
  // calls setup(), and registers it with the scheduler immediately.
  // Returns false if the id already exists, the type is unknown, or parentId
  // is non-empty and does not match an existing module.
  // core=255 (default) means "use the module's preferredCore()", matches instantiateFromArray().
  // Pass 0 or 1 explicitly to override the module's preference.
  bool addModule(const char* type, const char* id, JsonObjectConst props = JsonObjectConst{}, JsonObjectConst inputs = JsonObjectConst{}, uint8_t core = 255, const char* parentId = "");

  // Remove a module by id. Calls teardown(), unregisters from the scheduler,
  // and persists the updated module list.
  // Returns RemoveResult::HasChildren if the module has child modules (remove
  // children first).
  RemoveResult removeModule(const char* id);

  // Reorder the children of parentId (or root modules when parentId is "")
  // to match orderedIds. orderedIds must be a permutation of the current
  // children. Returns false if any id is unrecognised or the set doesn't match.
  // Persists the new order and, for EffectsLayer parents, triggers PhysMap rebuild.
  bool reorderChildren(const char* parentId, const std::vector<std::string>& orderedIds);

  // Replace the type of an existing module in-place, keeping its id, parent,
  // core, and children. Tears down the old instance, creates a new one of
  // newType, re-wires children to the new parent, re-runs setup on the whole
  // subtree, and calls parent->onChildrenReady() so layouts trigger PhysMap
  // rebuilds. Returns false if id is not found, newType is unknown, or the
  bool replaceModule(const char* id, const char* newType);

  // Update an existing module's input wiring at runtime. Calls setInput() for
  // each key-value pair in inputs, updates the persisted inputsJson, and marks
  // dirty so the next flushIfDirty() saves the new wiring. Does not re-run
  // setup(). Returns false if id is not found.
  bool rewireModule(const char* id, JsonObjectConst inputs);

  // --- REST API helpers -----------------------------------------------------

  // Look up a module by id. Returns nullptr if not found.
  StatefulModuleBase* findById(const std::string& id) const;

  // Serialise all module schemas into a JSON array (each entry includes "id",
  // "type", "parent_id"). Prepends ModuleManager's own schema.
  void getModulesJson(JsonArray out) const;

  // Serialise live state (control values + scheduler timings) for all modules.
  // Each entry includes "id" and optionally "parent_id".
  // Prepends the ModuleManager's own state as the first entry.
  void getStateJson(JsonArray out) const;

  // Total number of owned modules (roots + children combined).
  // Differs from Scheduler::moduleCount(), which counts only root modules.
  size_t ownedCount() const { return owned_.size(); }

  // True if any module set schemaDirty_ since the last clearSchemaDirty() call.
  // Used by the WS broadcast loop to trigger an early state push after a rebuildControls().
  bool hasSchemaDirty() const;
  // cppcheck-suppress duplInheritedMember
  void clearSchemaDirty();  // overrides base: iterates all owned modules, not just self

  // Fill `out` with all registered module type names (for GET /api/types).
  void getTypesJson(JsonArray out) const;

  // Serialise live health reports for all modules into a JSON object with the
  // same schema as test-results.json so GET /api/test can serve live data.
  // Format: { total, passed, failed, cases:[{name,status,detail},...] }
  void getHealthJson(JsonObject out) const;

  // Compact per-module summary (id, type, fps, avg_ms, health) for /api/system.
  void getSystemModulesJson(JsonArray out) const;

  // Calls fillSystemJson() on all owned modules; SystemStatusModule populates
  // top-level system fields (fps, heap, temp, chip info, firmware version, etc.).
  void fillSystemJson(JsonObject out) const override;

  // Build boot memory balance sheet JSON for GET /api/memory.
  // Fields: total_kb, free_at_start_kb, free_now_kb, largest_block_kb, frag_pct,
  // system_overhead_kb, modules (tree with setup_delta_kb per module).
  // Returns 0 values on PC (free_heap_bytes() == 0).
  void fillMemoryJson(JsonObject out) const;

  // Pack the pixel output of module `id` into buf via StatefulModuleBase::snapshot().
  bool pixelSnapshot(const std::string& id, std::vector<uint8_t>& buf) const;

  // Scan all owned modules and return the first non-empty pixel snapshot found.
  // Used when no specific id is known (e.g. user-added DriverLayer with auto id).
  bool pixelSnapshot(std::vector<uint8_t>& buf) const;

  // Zero-copy variant: returns a direct pointer into PreviewModule's PSRAM buffer.
  // No heap allocation; pointer is valid until the next loop() tick.
  bool pixelSnapshotRaw(const uint8_t*& data, size_t& len) const;

  // Apply a control update received via REST POST.
  bool setModuleControl(const char* id, const char* key, JsonVariantConst value);

  // Call once per scheduler tick. Flushes dirty module state to disk after
  // the debounce window has elapsed since the last setModuleControl() call.
  void flushIfDirty();

  // Override debounce window (default 2000 ms). Pass 0 in tests for immediate flushes.
  void setDebounceMs(uint32_t ms) { debounceMs_ = ms; }

  // Acquire the scheduler lock and return an RAII guard.
  // main.cpp wraps each scheduler.loop() call with this to prevent concurrent
  // addModule/removeModule from modifying the module vector mid-tick.
  // Usage:
  //   { auto lk = mm.beginTick(); scheduler.loop(); }
  std::unique_lock<std::mutex> beginTick() { return std::unique_lock<std::mutex>(schedulerMutex_); }

  // Override config file paths (for testing only).
  // statePath:  tried first; expected format {"modules":[...]}.
  // legacyPath: tried second; expected format [...] (flat array).
  // Call before setup(). Passing "" keeps the default for that slot.
  void setConfigPaths(const char* statePath, const char* legacyPath) {
    if (statePath && statePath[0]) configStatePath_ = statePath;
    if (legacyPath && legacyPath[0]) configLegacyPath_ = legacyPath;
  }

  // Disable all state file I/O (read and write).
  // Call before setup() in tests to prevent state files from contaminating
  // production state/ directories or from picking up stale production state.
  void disableStatePersistence() { inhibitState_ = true; }

 private:
  // Per-module entry: owns the instance and records its original config so it
  // can be re-serialised into state/modulemanager.json by saveState().
  struct Entry {
    std::string id;
    std::string type;
    std::unique_ptr<StatefulModuleBase> module;
    uint8_t core = 1;
    std::string propsJson;   // serialised "{...}" — original construction-time props
    std::string inputsJson;  // serialised "{...}" — original input wiring
    std::string parentId;    // id of the parent module, or "" for root modules
  };

  Scheduler& scheduler_;
  std::vector<Entry> owned_;

  // Config file paths — overridable via setConfigPaths() for tests.
  const char* configStatePath_ = "state/modulemanager.json";
  const char* configLegacyPath_ = "modules.json";

  // When true, all state file reads and writes are skipped (tests only).
  bool inhibitState_ = false;

  // Displayed as a read-only "module_count" control in the UI.
  uint32_t moduleCount_ = 0;

  // Guards concurrent access to control values and owned_ reads.
  // Lock order: always acquire schedulerMutex_ before controlMutex_ when
  // both are needed (addModule/removeModule); never the other way around.
  mutable std::mutex controlMutex_;

  // Guards scheduler_.add/remove and owned_ structural changes.
  // Acquired by addModule/removeModule (outer lock) and by beginTick()
  // (main-loop wrapper around scheduler.loop()).
  // Held for sub-millisecond durations on both sides — no hot-path impact.
  mutable std::mutex schedulerMutex_;

  uint32_t debounceMs_ = 2000;
  std::atomic<bool> dirty_{false};
  std::atomic<uint32_t> dirtyAtMs_{0};

  // Internal helpers
  void instantiateFromArray(JsonArrayConst arr);  // passes 1–5 of setup()
  void instantiateDefaultPipeline_();             // called on first boot, no config
  void saveManagerState();                        // write state/modulemanager.json
  // Apply a module's autoWireKeys() rules against the current owned_ list.
  // Caller must hold controlMutex_ (or be in single-threaded setup context).
  void applyAutoWire_(StatefulModuleBase* m);
  static uint32_t nowMs();
};
