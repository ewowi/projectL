#include "ModuleManager.h"
#include "Scheduler.h"
#include "TypeRegistry.h"
#include "pal/FileSystem.h"
#include "Logger.h"
#include "pal/Pal.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <unordered_map>
#include <cstdio>
#include <cstring>

// ---------------------------------------------------------------------------
// Constructor / StatefulModule setup
// ---------------------------------------------------------------------------

ModuleManager::ModuleManager(Scheduler& scheduler)
    : scheduler_(scheduler) {}

void ModuleManager::setup() {
    owned_.clear();
    moduleCount_ = 0;
    clearControls();

    // Register display control — value is updated whenever owned_ changes.
    addControl(moduleCount_, "module_count", "display");

    bool loaded = false;

    // Try state/modulemanager.json first (written by saveState after first run).
    std::string json = readFile(configStatePath_);
    if (!json.empty()) {
        JsonDocument doc;
        if (!deserializeJson(doc, json) && doc.is<JsonObject>()) {
            JsonArrayConst arr = doc["modules"].as<JsonArrayConst>();
            if (arr) {
                LOG_SETUP("[ModuleManager] loading from %s\n", configStatePath_);
                instantiateFromArray(arr);
                loaded = true;
            }
        }
        if (!loaded)
            LOG_SETUP("[ModuleManager] %s malformed — falling back to %s\n",
                      configStatePath_, configLegacyPath_);
    }

    // First-boot fallback: load legacy modules.json (flat array format).
    if (!loaded) {
        json = readFile(configLegacyPath_);
        if (!json.empty()) {
            JsonDocument doc;
            DeserializationError err = deserializeJson(doc, json);
            if (!err) {
                JsonArrayConst arr = doc.as<JsonArrayConst>();
                if (arr) {
                    LOG_SETUP("[ModuleManager] first boot — loading from %s\n", configLegacyPath_);
                    instantiateFromArray(arr);
                    loaded = true;
                } else {
                    LOG_SETUP("[ModuleManager] %s must be a JSON array\n", configLegacyPath_);
                }
            } else {
                LOG_SETUP("[ModuleManager] JSON parse error in %s: %s\n",
                          configLegacyPath_, err.c_str());
            }
        } else {
            LOG_SETUP("[ModuleManager] neither %s nor %s found\n",
                      configStatePath_, configLegacyPath_);
        }
    }

    moduleCount_ = (uint32_t)owned_.size();

    // Auto-create default pipeline if no DriverLayer+EffectsLayer pair found.
    // Skipped in tests (inhibitState_ == true) since tests manage their own modules.
    if (!inhibitState_) {
        bool hasDriver = false, hasEffects = false;
        for (const auto& e : owned_) {
            if (e.type == "DriverLayer")  hasDriver  = true;
            if (e.type == "EffectsLayer") hasEffects = true;
        }
        if (!hasDriver && !hasEffects) {
            LOG_SETUP("[ModuleManager] no pipeline found — creating default\n");
            instantiateDefaultPipeline_();
        }
    }
}

void ModuleManager::teardown() {
    saveAllState();
    // owned_ intentionally not cleared — Scheduler still holds raw pointers.
    // owned_.clear() happens at the start of the next setup() call.
}

// ---------------------------------------------------------------------------
// StatefulModule: save / load module list
// ---------------------------------------------------------------------------

void ModuleManager::saveState(JsonObject state) const {
    JsonArray arr = state["modules"].to<JsonArray>();
    for (const auto& e : owned_) {
        JsonObject obj = arr.add<JsonObject>();
        obj["id"]   = e.id;
        obj["type"] = e.type;
        obj["core"] = e.core;

        if (!e.parentId.empty())
            obj["parent_id"] = e.parentId;

        if (!e.propsJson.empty() && e.propsJson != "{}") {
            JsonDocument tmp;
            if (!deserializeJson(tmp, e.propsJson))
                obj["props"] = tmp.as<JsonObject>();
        }
        if (!e.inputsJson.empty() && e.inputsJson != "{}") {
            JsonDocument tmp;
            if (!deserializeJson(tmp, e.inputsJson))
                obj["inputs"] = tmp.as<JsonObject>();
        }
    }
}

void ModuleManager::loadState(JsonObjectConst /*state*/) {
    // Module list loading is handled in setup() to ensure the scheduler and
    // filesystem are fully initialised before modules are instantiated.
    // This override exists to satisfy the StatefulModule interface.
}

void ModuleManager::healthReport(char* buf, size_t len) const {
    snprintf(buf, len, "modules=%u", (unsigned)owned_.size());
}

void ModuleManager::getHealthJson(JsonObject out) const {
    std::lock_guard<std::mutex> lk(controlMutex_);
    JsonArray cases = out["cases"].to<JsonArray>();
    char buf[256];
    for (const auto& entry : owned_) {
        entry.module->healthReport(buf, sizeof(buf));
        JsonObject c = cases.add<JsonObject>();
        c["name"]   = entry.id + " (" + entry.type + ")";
        c["status"] = "pass";
        c["detail"] = buf;
    }
    out["total"]  = (int)owned_.size();
    out["passed"] = (int)owned_.size();
    out["failed"] = 0;
}

void ModuleManager::getSystemModulesJson(JsonArray out) const {
    std::lock_guard<std::mutex> lk(controlMutex_);
    char buf[256];
    for (const auto& entry : owned_) {
        JsonObject obj = out.add<JsonObject>();
        obj["id"]   = entry.id;
        obj["type"] = entry.type;
        const ModuleTiming* schT = scheduler_.timingFor(entry.module.get());
        const ModuleTiming& selfT = entry.module->timing();
        const ModuleTiming* t = schT ? schT : (selfT.count > 0 ? &selfT : nullptr);
        if (t) {
            obj["fps"]    = t->fps();
            obj["avg_ms"] = t->avgMs();
            obj["min_ms"] = t->minMs();
            obj["max_ms"] = t->maxMs();
        }
        entry.module->healthReport(buf, sizeof(buf));
        obj["health"] = buf;
    }
}

void ModuleManager::fillSystemJson(JsonObject out) const {
    std::lock_guard<std::mutex> lk(controlMutex_);
    for (const auto& entry : owned_)
        entry.module->fillSystemJson(out);  // only SystemStatusModule does anything
}

// ---------------------------------------------------------------------------
// Internal helpers
// ---------------------------------------------------------------------------

// Five-pass instantiation from a JSON array of module configs.
// Each config entry: { "id", "type", "props"?, "inputs"?, "core"?, "parent_id"? }
// Passes are ordered so that every dependency is satisfied before it is needed:
//   Pass 1 — create instances and apply props (no cross-module references yet)
//   Pass 2 — resolve input wiring (all instances exist)
//   Pass 3 — load persisted state (all wiring is in place)
//   Pass 4 — wire parent-child links (addChild on parent for each child entry)
//   Pass 5 — register ONLY root modules with the Scheduler; children are driven
//             by their parent's runLoop(), so adding them to the Scheduler would
//             double-execute them.
void ModuleManager::instantiateFromArray(JsonArrayConst arr) {
    // Track pre-existing size so Passes 3-5 only run on newly added entries.
    // Passes 1-2 must still see all entries for wiring lookups.
    const size_t prevSize = owned_.size();

    // Pass 1: create all modules and apply construction-time props.
    for (JsonObjectConst obj : arr) {
        const char* id   = obj["id"]   | "";
        const char* type = obj["type"] | "";
        if (!id[0] || !type[0]) {
            LOG_SETUP("[ModuleManager] skipping entry with missing 'id' or 'type'\n");
            continue;
        }

        StatefulModule* m = TypeRegistry::instance().create(type);
        if (!m) continue;

        if (obj["props"].is<JsonObjectConst>())
            m->setProps(obj["props"].as<JsonObjectConst>());

        uint8_t     core     = m->preferredCore();  // always derive from type; saved "core" field is informational only
        std::string parentId = obj["parent_id"] | std::string("");

        std::string propsJson, inputsJson;
        serializeJson(obj["props"],  propsJson);
        serializeJson(obj["inputs"], inputsJson);

        owned_.push_back({std::string(id), std::string(type),
                          std::unique_ptr<StatefulModule>(m), core,
                          propsJson, inputsJson, parentId});
    }

    // Pass 2: resolve input wiring.
    for (auto& entry : owned_) {
        for (JsonObjectConst obj : arr) {
            if (entry.id != (obj["id"] | "")) continue;
            if (!obj["inputs"].is<JsonObjectConst>()) break;

            for (JsonPairConst kv : obj["inputs"].as<JsonObjectConst>()) {
                const char*     key      = kv.key().c_str();
                const char*     sourceId = kv.value() | "";
                StatefulModule* src      = findById(sourceId);
                if (src)
                    entry.module->setInput(key, src);
                else
                    LOG_SETUP("[ModuleManager] input '%s' references unknown id '%s'\n",
                              key, sourceId);
            }
            break;
        }
    }

    // Pass 2b: auto-wire when no explicit inputs were saved.
    // Mirrors the addModule() auto-wiring so reloads from state produce the same
    // topology as a fresh UI-driven add with inputs:null.
    for (auto& entry : owned_) {
        bool hasInputs = (entry.inputsJson != "null" &&
                          entry.inputsJson != "{}"   &&
                          !entry.inputsJson.empty());
        if (hasInputs) continue;

        if (!entry.parentId.empty()) {
            StatefulModule* parent = findById(entry.parentId);
            if (parent) {
                entry.module->setInput("layer",  parent);
                entry.module->setInput("source", parent);
            }
        }
        if (entry.type == "DriverLayer") {
            for (auto& other : owned_) {
                if (other.type == "EffectsLayer")
                    entry.module->setInput("source", other.module.get());
            }
        }
        if (entry.type == "EffectsLayer") {
            for (auto& other : owned_) {
                if (other.type == "DriverLayer") {
                    entry.module->setInput("driver", other.module.get());
                    break;  // wire to first DriverLayer only
                }
            }
        }
    }

    // Pass 3: load persisted state for newly added modules only.
    // Skipped when inhibitState_ is set. Starting from prevSize avoids
    // reloading state for modules that were added by a previous call to
    // instantiateFromArray (e.g. when instantiateDefaultPipeline_ runs
    // after mm.setup() has already loaded the pipeline from state).
    if (!inhibitState_) {
        for (size_t i = prevSize; i < owned_.size(); ++i) {
            auto& entry = owned_[i];
            std::string statePath = std::string("state/") + entry.id + ".json";
            std::string stateJson = readFile(statePath.c_str());
            if (!stateJson.empty()) {
                JsonDocument stateDoc;
                if (!deserializeJson(stateDoc, stateJson)) {
                    entry.module->loadState(stateDoc.as<JsonObjectConst>());
                    entry.module->loadBaseState(stateDoc.as<JsonObjectConst>());
                    LOG_STATE("[ModuleManager] state %s -> %s\n",
                              statePath.c_str(), stateJson.c_str());
                }
            }
        }
    }

    // Pass 4: wire parent-child relationships for newly added modules only.
    for (size_t i = prevSize; i < owned_.size(); ++i) {
        auto& entry = owned_[i];
        if (entry.parentId.empty()) continue;
        StatefulModule* parent = findById(entry.parentId);
        if (parent)
            parent->addChild(entry.module.get());
        else
            LOG_SETUP("[ModuleManager] parent_id '%s' not found for '%s'\n",
                      entry.parentId.c_str(), entry.id.c_str());
    }

    // Pass 5: register only NEW root modules with the Scheduler.
    // Starting from prevSize prevents double-registration when this function
    // is called a second time (e.g. instantiateDefaultPipeline_ after setup).
    // Double-registration would cause loop() to run twice per tick, which
    // crashes hardware drivers (e.g. FastLED RMT semaphore) on the second call.
    for (size_t i = prevSize; i < owned_.size(); ++i) {
        auto& entry = owned_[i];
        if (entry.parentId.empty())
            scheduler_.add(entry.module.get(), entry.core);
    }
}

void ModuleManager::instantiateDefaultPipeline_() {
    // Skip when used as a library — DriverLayer is only registered in standalone projectMM.
    // A library consumer (e.g. FastLED-MM) provides its own default pipeline via addModule()
    // after mm.setup() returns.
    if (!TypeRegistry::instance().hasType("DriverLayer")) {
        LOG_SETUP("[ModuleManager] default pipeline skipped — DriverLayer not registered\n");
        return;
    }

    // Minimal first-boot pipeline: DriverLayer + GridLayout (10×10×1) + EffectsLayer
    // + RipplesEffectModule + PreviewModule. Pass 2b auto-wiring handles the
    // DriverLayer↔EffectsLayer cross-links; PreviewModule needs an explicit input.
    const char* json = R"([
        {"id":"driver1","type":"DriverLayer"},
        {"id":"grid1","type":"GridLayout","parent_id":"driver1"},
        {"id":"effects1","type":"EffectsLayer"},
        {"id":"ripples1","type":"RipplesEffectModule","parent_id":"effects1"},
        {"id":"preview1","type":"PreviewModule","props":{"width":10,"height":10},"inputs":{"source":"driver1"}}
    ])";
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, json);
    if (err) {
        LOG_SETUP("[ModuleManager] default pipeline parse failed: %s\n", err.c_str());
        return;
    }
    instantiateFromArray(doc.as<JsonArrayConst>());
    moduleCount_ = (uint32_t)owned_.size();
    saveManagerState();
}

void ModuleManager::saveAllState() {
    if (inhibitState_) return;  // tests only — skip all file writes

    makeDirectory("state");

    for (auto& entry : owned_) {
        JsonDocument stateDoc;
        JsonObject   stateObj = stateDoc.to<JsonObject>();
        entry.module->saveState(stateObj);
        entry.module->saveBaseState(stateObj);

        if (stateObj.size() > 0) {
            std::string output;
            serializeJson(stateDoc, output);
            std::string statePath = std::string("state/") + entry.id + ".json";
            if (writeFile(statePath.c_str(), output))
                LOG_STATE("[ModuleManager] state %s <- %s\n",
                          statePath.c_str(), output.c_str());
            else
                LOG_SETUP("[ModuleManager] could not write state: %s\n",
                          statePath.c_str());
        }
    }

    saveManagerState();
}

void ModuleManager::saveManagerState() {
    makeDirectory("state");

    JsonDocument doc;
    saveState(doc.to<JsonObject>());

    std::string output;
    serializeJson(doc, output);

    if (writeFile(configStatePath_, output))
        LOG_STATE("[ModuleManager] state %s <- %s\n", configStatePath_, output.c_str());
    else
        LOG_SETUP("[ModuleManager] could not write %s\n", configStatePath_);
}

// ---------------------------------------------------------------------------
// Runtime add / remove
// ---------------------------------------------------------------------------

bool ModuleManager::addModule(const char* type, const char* id,
                              JsonObjectConst props, JsonObjectConst inputs,
                              uint8_t core, const char* parentId) {
    // Acquire the scheduler lock FIRST (outer) to prevent races with loop().
    std::lock_guard<std::mutex> sk(schedulerMutex_);

    {
        std::lock_guard<std::mutex> lk(controlMutex_);
        if (findById(id)) {
            LOG_SETUP("[ModuleManager] addModule: id '%s' already exists\n", id);
            return false;
        }
        // Validate parent exists if specified.
        if (parentId && parentId[0] && !findById(parentId)) {
            LOG_SETUP("[ModuleManager] addModule: parent_id '%s' not found\n", parentId);
            return false;
        }
    }

    StatefulModule* m = TypeRegistry::instance().create(type);
    if (!m) return false;  // TypeRegistry already logged the error

    if (props)
        m->setProps(props);

    // Resolve input wiring against the current module set.
    if (inputs) {
        std::lock_guard<std::mutex> lk(controlMutex_);
        for (JsonPairConst kv : inputs) {
            const char*     key      = kv.key().c_str();
            const char*     sourceId = kv.value() | "";
            StatefulModule* src      = findById(sourceId);
            if (src)
                m->setInput(key, src);
            else
                LOG_SETUP("[ModuleManager] addModule: input '%s' unknown id '%s'\n",
                          key, sourceId);
        }
    } else {
        // No explicit inputs: apply automatic wiring conventions.
        // Wire parent as "layer" (effects) and "source" (consumers/preview).
        // Each module ignores keys it doesn't handle, so calling both is safe.
        if (parentId && parentId[0]) {
            std::lock_guard<std::mutex> lk(controlMutex_);
            StatefulModule* parent = findById(parentId);
            if (parent) {
                m->setInput("layer",  parent);
                m->setInput("source", parent);
            }
        }
        // DriverLayer: wire any existing EffectsLayers as sources.
        if (strcmp(type, "DriverLayer") == 0) {
            std::lock_guard<std::mutex> lk(controlMutex_);
            for (const auto& e : owned_) {
                if (e.type == "EffectsLayer")
                    m->setInput("source", e.module.get());
            }
        }
        // EffectsLayer: wire to first existing DriverLayer — both directions.
        // "driver" on the EffectsLayer enables driver-sized buffer allocation.
        // "source" on the DriverLayer registers this layer as a pixel data source.
        if (strcmp(type, "EffectsLayer") == 0) {
            std::lock_guard<std::mutex> lk(controlMutex_);
            for (const auto& e : owned_) {
                if (e.type == "DriverLayer") {
                    m->setInput("driver",  e.module.get());
                    e.module->setInput("source", m);
                    break;
                }
            }
        }
    }

    // Load any pre-existing saved state (e.g. a module that was removed earlier).
    if (!inhibitState_) {
        std::string statePath = std::string("state/") + id + ".json";
        std::string stateJson = readFile(statePath.c_str());
        if (!stateJson.empty()) {
            JsonDocument stateDoc;
            if (!deserializeJson(stateDoc, stateJson))
                m->loadState(stateDoc.as<JsonObjectConst>());
        }
    }

    // runSetup() instead of setup(): recursively sets up any children this
    // module adds to itself during its own setup() call.
    m->runSetup();

    bool isChild = parentId && parentId[0];
    if (isChild) {
        // Child module: attach to parent; parent's runLoop() drives it each tick.
        // Do NOT add to the Scheduler — that would double-execute it.
        std::lock_guard<std::mutex> lk(controlMutex_);
        StatefulModule* parent = findById(parentId);
        if (parent) {
            parent->addChild(m);
            parent->onChildrenReady();  // let parent react to new child (e.g. DriverLayer resizes from Layout)
        }
    } else {
        scheduler_.add(m, core);  // safe: schedulerMutex_ held, loop() is blocked
    }

    std::string propsJson, inputsJson;
    serializeJson(props,  propsJson);
    serializeJson(inputs, inputsJson);

    {
        std::lock_guard<std::mutex> lk(controlMutex_);
        owned_.push_back({std::string(id), std::string(type),
                          std::unique_ptr<StatefulModule>(m), core,
                          propsJson, inputsJson,
                          std::string(parentId ? parentId : "")});
        moduleCount_ = (uint32_t)owned_.size();
    }

    // Persist the updated module list immediately (structural change, no debounce).
    saveManagerState();

    LOG_SETUP("[ModuleManager] added module id='%s' type='%s' parent='%s'\n",
              id, type, parentId ? parentId : "");
    return true;
}

RemoveResult ModuleManager::removeModule(const char* id) {
    // Acquire the scheduler lock FIRST (outer) to prevent races with loop().
    std::lock_guard<std::mutex> sk(schedulerMutex_);

    std::lock_guard<std::mutex> lk(controlMutex_);

    for (size_t i = 0; i < owned_.size(); ++i) {
        if (owned_[i].id != id) continue;

        if (owned_[i].module->isPermanent()) {
            LOG_SETUP("[ModuleManager] removeModule: '%s' is permanent\n", id);
            return RemoveResult::Permanent;
        }

        // Reject if any module has this one as its parent.
        for (const auto& e : owned_) {
            if (e.parentId == id) {
                LOG_SETUP("[ModuleManager] removeModule: '%s' has children — remove children first\n", id);
                return RemoveResult::HasChildren;
            }
        }

        StatefulModule* m        = owned_[i].module.get();
        const std::string pid    = owned_[i].parentId;

        // runTeardown() instead of teardown(): recursively tears down children
        // (deepest-first) before the module itself releases its resources.
        m->runTeardown();

        if (!pid.empty()) {
            // Child module: detach from parent's children_ list.
            StatefulModule* parent = findById(pid);
            if (parent) parent->removeChild(m);
        } else {
            scheduler_.remove(m);  // safe: schedulerMutex_ held, loop() is blocked
        }

        owned_.erase(owned_.begin() + i);
        moduleCount_ = (uint32_t)owned_.size();

        saveManagerState();

        LOG_SETUP("[ModuleManager] removed module id='%s'\n", id);
        return RemoveResult::Ok;
    }

    LOG_SETUP("[ModuleManager] removeModule: id '%s' not found\n", id);
    return RemoveResult::NotFound;
}

bool ModuleManager::replaceModule(const char* id, const char* newType) {
    std::lock_guard<std::mutex> sk(schedulerMutex_);
    std::lock_guard<std::mutex> lk(controlMutex_);

    // Find entry.
    size_t idx = owned_.size();
    for (size_t i = 0; i < owned_.size(); ++i) {
        if (owned_[i].id == id) { idx = i; break; }
    }
    if (idx == owned_.size()) return false;
    auto& entry = owned_[idx];
    if (entry.module->isPermanent()) return false;

    StatefulModule* oldModule = entry.module.get();
    const std::string parentId = entry.parentId;
    const uint8_t core = entry.core;

    // Create new module first — bail before any teardown if type is unknown.
    StatefulModule* newModule = TypeRegistry::instance().create(newType);
    if (!newModule) return false;

    // Tear down old module's own resources only (not children — they stay alive).
    oldModule->teardown();

    // Detach old module from its parent or the scheduler.
    if (!parentId.empty()) {
        StatefulModule* parent = findById(parentId);
        if (parent) parent->removeChild(oldModule);
    } else {
        scheduler_.remove(oldModule);
    }

    // Wire new module's inputs using the same conventions as addModule().
    if (!parentId.empty()) {
        StatefulModule* parent = findById(parentId);
        if (parent) {
            newModule->setInput("layer",  parent);
            newModule->setInput("source", parent);
        }
    }
    if (strcmp(newType, "DriverLayer") == 0) {
        for (const auto& e : owned_)
            if (e.type == "EffectsLayer")
                newModule->setInput("source", e.module.get());
    }
    if (strcmp(newType, "EffectsLayer") == 0) {
        for (const auto& e : owned_) {
            if (e.type == "DriverLayer") {
                newModule->setInput("driver", e.module.get());
                e.module->setInput("source", newModule);
                break;
            }
        }
    }

    // Re-wire and re-attach children to the new module, then run the full subtree setup.
    for (const auto& e : owned_) {
        if (e.parentId != std::string(id)) continue;
        StatefulModule* child = e.module.get();
        child->setInput("layer",  newModule);
        child->setInput("source", newModule);
        newModule->addChild(child);
    }
    // runSetup clears controls, calls setup(), then recursively re-setups all children.
    newModule->runSetup();

    // Attach new module to its parent or the scheduler.
    if (!parentId.empty()) {
        StatefulModule* parent = findById(parentId);
        if (parent) {
            parent->addChild(newModule);
            parent->onChildrenReady();  // e.g. DriverLayer rebuilds PhysMap for new Layout
        }
    } else {
        scheduler_.add(newModule, core);
    }

    // Swap the entry in-place (children keep their own entries unchanged).
    entry.module.reset(newModule);
    entry.type    = newType;
    entry.propsJson  = "{}";
    entry.inputsJson = "{}";

    saveManagerState();
    LOG_SETUP("[ModuleManager] replaced id='%s' with type='%s'\n", id, newType);
    return true;
}

bool ModuleManager::reorderChildren(const char* parentId,
                                    const std::vector<std::string>& orderedIds) {
    std::lock_guard<std::mutex> sk(schedulerMutex_);
    std::lock_guard<std::mutex> lk(controlMutex_);

    const bool isRoot = (!parentId || parentId[0] == '\0');

    // Collect current entries that match the requested parent.
    std::vector<size_t> positions;  // indices into owned_
    for (size_t i = 0; i < owned_.size(); ++i)
        if (owned_[i].parentId == (isRoot ? "" : std::string(parentId)))
            positions.push_back(i);

    if (positions.size() != orderedIds.size()) return false;

    // Map id → owned_ index.
    std::unordered_map<std::string, size_t> idToIdx;
    for (size_t pos : positions) idToIdx[owned_[pos].id] = pos;

    // Build the new ordered sequence of owned_ indices.
    std::vector<size_t> newPositions;
    newPositions.reserve(orderedIds.size());
    for (const auto& id : orderedIds) {
        auto it = idToIdx.find(id);
        if (it == idToIdx.end()) return false;
        newPositions.push_back(it->second);
    }

    // Build new Module* order for Scheduler / parent children_ array.
    std::vector<Module*> newModulePtrs;
    newModulePtrs.reserve(newPositions.size());
    for (size_t pos : newPositions)
        newModulePtrs.push_back(owned_[pos].module.get());

    if (isRoot) {
        if (!scheduler_.reorderModules(newModulePtrs)) return false;
    } else {
        StatefulModule* parent = nullptr;
        for (const auto& e : owned_)
            if (e.id == parentId) { parent = e.module.get(); break; }
        if (!parent) return false;
        if (!parent->reorderChildren(newModulePtrs.data(),
                                     (uint8_t)newModulePtrs.size())) return false;
    }

    // Reorder owned_ entries to match — keeps JSON serialisation order consistent.
    // Swap entries in-place using the position map.
    std::vector<Entry> reordered;
    reordered.reserve(owned_.size());
    std::vector<bool> moved(owned_.size(), false);

    // First: emit non-affected entries in original order, interleaving the
    // reordered block at the position of the first affected entry.
    bool blockEmitted = false;
    for (size_t i = 0; i < owned_.size(); ++i) {
        if (moved[i]) continue;
        bool isAffected = (std::find(positions.begin(), positions.end(), i) != positions.end());
        if (isAffected && !blockEmitted) {
            for (size_t pos : newPositions) {
                reordered.push_back(std::move(owned_[pos]));
                moved[pos] = true;
            }
            blockEmitted = true;
        } else if (!isAffected) {
            reordered.push_back(std::move(owned_[i]));
            moved[i] = true;
        }
    }
    owned_ = std::move(reordered);

    saveAllState();
    return true;
}

// ---------------------------------------------------------------------------
// REST API
// ---------------------------------------------------------------------------

StatefulModule* ModuleManager::findById(const std::string& id) const {
    for (const auto& entry : owned_)
        if (entry.id == id) return entry.module.get();
    return nullptr;
}

void ModuleManager::getModulesJson(JsonArray out) const {
    std::lock_guard<std::mutex> lk(controlMutex_);

    for (const auto& entry : owned_) {
        if (!entry.module->isVisible()) continue;
        JsonObject obj = out.add<JsonObject>();
        obj["id"]        = entry.id;
        obj["type"]      = entry.type;
        obj["permanent"] = entry.module->isPermanent();
        obj["core"]      = entry.core;
        if (!entry.parentId.empty())
            obj["parent_id"] = entry.parentId;
        obj["class_size_bytes"] = (unsigned)entry.module->classSize();
        obj["heap_size_bytes"]  = (unsigned)entry.module->heapSize();
        obj["psram_size_bytes"] = (unsigned)entry.module->psramSize();
        // Root modules: Scheduler wall-clock (self + children). Children: own self-timing.
        const ModuleTiming* schT = scheduler_.timingFor(entry.module.get());
        const ModuleTiming& selfT = entry.module->timing();
        const ModuleTiming* t = schT ? schT : (selfT.count > 0 ? &selfT : nullptr);
        if (t) {
            obj["fps"]    = t->fps();
            obj["avg_ms"] = t->avgMs();
            obj["min_ms"] = t->minMs();
            obj["max_ms"] = t->maxMs();
        }
        entry.module->getSchema(obj);
    }
}

void ModuleManager::getTypesJson(JsonArray out) const {
    TypeRegistry::instance().getTypesDetailed(out);
}

void ModuleManager::getStateJson(JsonArray out) const {
    std::lock_guard<std::mutex> lk(controlMutex_);

    for (const auto& entry : owned_) {
        if (!entry.module->isVisible()) continue;
        JsonObject obj = out.add<JsonObject>();
        obj["id"] = entry.id;
        if (!entry.parentId.empty())
            obj["parent_id"] = entry.parentId;
        entry.module->getControlValues(obj["controls"].to<JsonObject>());
        // Root modules: Scheduler wall-clock timing = self + children (total cost).
        // Children: StatefulModule self-timing = own loop() only.
        // Both are exposed so the UI can show each module's individual contribution.
        const ModuleTiming* schT = scheduler_.timingFor(entry.module.get());
        const ModuleTiming& selfT = entry.module->timing();
        const ModuleTiming* t = schT ? schT : (selfT.count > 0 ? &selfT : nullptr);
        if (t) {
            JsonObject tim = obj["timing"].to<JsonObject>();
            tim["avgMs"] = t->avgMs();
            tim["minMs"] = t->minMs();
            tim["maxMs"] = t->maxMs();
            tim["fps"]   = t->fps();
        }
    }
}

bool ModuleManager::pixelSnapshot(const std::string& id,
                                  std::vector<uint8_t>& buf) const {
    StatefulModule* m = findById(id);
    return m && m->snapshot(buf);
}

bool ModuleManager::pixelSnapshot(std::vector<uint8_t>& buf) const {
    for (const auto& entry : owned_)
        if (strcmp(entry.module->name(), "PreviewModule") == 0)
            return entry.module->snapshot(buf);
    return false;
}

bool ModuleManager::pixelSnapshotRaw(const uint8_t*& data, size_t& len) const {
    for (const auto& entry : owned_)
        if (strcmp(entry.module->name(), "PreviewModule") == 0)
            return entry.module->snapshotRaw(data, len);
    return false;
}

bool ModuleManager::setModuleControl(const char* id, const char* key,
                                     JsonVariantConst value) {
    // Lock order: schedulerMutex_ first, then controlMutex_.
    // This blocks any in-progress scheduler tick while the control change
    // (and any resulting buffer reallocation) runs to completion.
    std::lock_guard<std::mutex> sk(schedulerMutex_);
    std::lock_guard<std::mutex> lk(controlMutex_);

    // Allow targeting ModuleManager itself via its kId.
    StatefulModule* m = (strcmp(id, kId) == 0)
                        ? static_cast<StatefulModule*>(this)
                        : findById(id);
    if (!m) return false;
    if (!m->setControl(key, value)) return false;
    dirty_.store(true, std::memory_order_relaxed);
    dirtyAtMs_.store(nowMs(), std::memory_order_relaxed);
    return true;
}

void ModuleManager::flushIfDirty() {
    if (!dirty_.load(std::memory_order_relaxed)) return;
    if (nowMs() - dirtyAtMs_.load(std::memory_order_relaxed) < debounceMs_) return;
    saveAllState();
    dirty_.store(false, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// Platform clock
// ---------------------------------------------------------------------------

uint32_t ModuleManager::nowMs() {
    return pal::millis();
}
