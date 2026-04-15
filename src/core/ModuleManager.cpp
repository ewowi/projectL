#include "ModuleManager.h"
#include "Scheduler.h"
#include "TypeRegistry.h"
#include "FileSystem.h"
#include "Logger.h"
#include <ArduinoJson.h>
#include <cstdio>

#ifdef ARDUINO
#  include <Arduino.h>   // millis()
#else
#  include <chrono>
#endif

ModuleManager::ModuleManager(Scheduler& scheduler, const char* configPath)
    : scheduler_(scheduler), configPath_(configPath) {}

void ModuleManager::setup() {
    // Clear previous modules (safe: scheduler.teardown() must have been called first).
    owned_.clear();

    // Load and parse the config file.
    std::string json = readFile(configPath_);
    if (json.empty()) {
        LOG_SETUP("[ModuleManager] config not found or empty: %s\n", configPath_);
        return;
    }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, json);
    if (err) {
        LOG_SETUP("[ModuleManager] JSON parse error in %s: %s\n",
                  configPath_, err.c_str());
        return;
    }

    JsonArray arr = doc.as<JsonArray>();
    if (!arr) {
        LOG_SETUP("[ModuleManager] %s must be a JSON array\n", configPath_);
        return;
    }

    // Pass 1: create all modules and apply construction-time props.
    for (JsonObject obj : arr) {
        const char* id   = obj["id"]   | "";
        const char* type = obj["type"] | "";
        if (!id[0] || !type[0]) {
            LOG_SETUP("[ModuleManager] skipping entry with missing 'id' or 'type'\n");
            continue;
        }

        StatefulModule* m = TypeRegistry::instance().create(type);
        if (!m) continue;  // TypeRegistry already printed an error

        if (obj["props"].is<JsonObjectConst>())
            m->setProps(obj["props"].as<JsonObjectConst>());

        uint8_t core = obj["core"] | uint8_t(1);  // default Core 1 (app core)
        owned_.push_back({std::string(id), std::unique_ptr<StatefulModule>(m), core});
    }

    // Pass 2: resolve input wiring (references to other modules by id).
    for (auto& entry : owned_) {
        for (JsonObject obj : arr) {
            if (entry.id != (obj["id"] | "")) continue;

            if (!obj["inputs"].is<JsonObjectConst>()) break;

            JsonObjectConst inputs = obj["inputs"].as<JsonObjectConst>();
            for (JsonPairConst kv : inputs) {
                const char* key      = kv.key().c_str();
                const char* sourceId = kv.value() | "";
                StatefulModule* src  = findById(sourceId);
                if (src)
                    entry.module->setInput(key, src);
                else
                    LOG_SETUP("[ModuleManager] input '%s' references unknown id '%s'\n",
                              key, sourceId);
            }
            break;
        }
    }

    // Pass 3: load saved state then register each module with the scheduler.
    for (auto& entry : owned_) {
        std::string statePath = std::string("state/") + entry.id + ".json";
        std::string stateJson = readFile(statePath.c_str());
        if (!stateJson.empty()) {
            JsonDocument stateDoc;
            if (!deserializeJson(stateDoc, stateJson)) {
                entry.module->loadState(stateDoc.as<JsonObjectConst>());
                LOG_STATE("[ModuleManager] state %s -> %s\n", statePath.c_str(), stateJson.c_str());
            }
        }

        scheduler_.add(entry.module.get(), entry.core);
    }
}

void ModuleManager::saveAllState() {
    bool dirCreated = false;

    for (auto& entry : owned_) {
        JsonDocument stateDoc;
        JsonObject   stateObj = stateDoc.to<JsonObject>();
        entry.module->saveState(stateObj);

        if (stateObj.size() > 0) {
            if (!dirCreated) {
                makeDirectory("state");
                dirCreated = true;
            }
            std::string output;
            serializeJson(stateDoc, output);
            std::string statePath = std::string("state/") + entry.id + ".json";
            if (writeFile(statePath.c_str(), output))
                LOG_STATE("[ModuleManager] state %s <- %s\n", statePath.c_str(), output.c_str());
            else
                LOG_SETUP("[ModuleManager] could not write state: %s\n", statePath.c_str());
        }
    }
}

void ModuleManager::teardown() {
    saveAllState();
    // owned_ is intentionally NOT cleared here — the Scheduler still holds raw
    // pointers into these objects and will call teardown() on each of them.
    // owned_.clear() happens at the start of the next setup() call.
}

StatefulModule* ModuleManager::findById(const std::string& id) const {
    for (const auto& entry : owned_)
        if (entry.id == id) return entry.module.get();
    return nullptr;
}

// ---- REST API ----------------------------------------------------------------

void ModuleManager::getStateJson(JsonArray out) const {
    std::lock_guard<std::mutex> lk(controlMutex_);
    for (size_t i = 0; i < owned_.size(); ++i) {
        const auto& entry = owned_[i];
        JsonObject obj = out.add<JsonObject>();
        obj["id"] = entry.id;
        entry.module->getControlValues(obj["controls"].to<JsonObject>());
        if (i < scheduler_.moduleCount()) {
            const ModuleTiming& t = scheduler_.timingFor(i);
            JsonObject tim = obj["timing"].to<JsonObject>();
            tim["avgMs"] = t.avgMs();
            tim["minMs"] = t.minMs();
            tim["maxMs"] = t.maxMs();
            tim["fps"]   = t.fps();
        }
    }
}

bool ModuleManager::pixelSnapshot(const std::string& id, std::vector<uint8_t>& buf) const {
    StatefulModule* m = findById(id);
    return m && m->snapshot(buf);
}

void ModuleManager::getModulesJson(JsonArray out) const {
    std::lock_guard<std::mutex> lk(controlMutex_);
    for (const auto& entry : owned_) {
        JsonObject obj = out.add<JsonObject>();
        obj["id"] = entry.id;
        entry.module->getSchema(obj);
    }
}

bool ModuleManager::setModuleControl(const char* id, const char* key,
                                     JsonVariantConst value) {
    std::lock_guard<std::mutex> lk(controlMutex_);
    StatefulModule* m = findById(id);
    if (!m) return false;
    if (!m->setControl(key, value)) return false;
    dirty_.store(true,  std::memory_order_relaxed);
    dirtyAtMs_.store(nowMs(), std::memory_order_relaxed);
    return true;
}

void ModuleManager::flushIfDirty() {
    if (!dirty_.load(std::memory_order_relaxed)) return;
    if (nowMs() - dirtyAtMs_.load(std::memory_order_relaxed) < debounceMs_) return;
    saveAllState();
    dirty_.store(false, std::memory_order_relaxed);
}

uint32_t ModuleManager::nowMs() {
#ifdef ARDUINO
    return millis();
#else
    using namespace std::chrono;
    return (uint32_t)duration_cast<milliseconds>(
        steady_clock::now().time_since_epoch()).count();
#endif
}
