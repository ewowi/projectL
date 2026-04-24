#pragma once
// Embedded entry-point helper — not compiled on PC.
#if defined(ARDUINO) || defined(IDF_VER)

#include "core/ModuleManager.h"
#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>

class Scheduler;
class HttpServer;
class WsServer;

namespace pal {

// Returns true if any registered module has the given type name.
// Use in a firstBootFn to guard one-time module creation.
inline bool hasModuleType(ModuleManager& mm, const char* type) {
    JsonDocument doc;
    mm.getModulesJson(doc.to<JsonArray>());
    for (JsonObjectConst m : doc.as<JsonArray>())
        if (strcmp(m["type"] | "", type) == 0) return true;
    return false;
}

// Returns the id of the first module matching the given type, or "" if none found.
inline std::string firstModuleIdOfType(ModuleManager& mm, const char* type) {
    JsonDocument doc;
    mm.getModulesJson(doc.to<JsonArray>());
    for (JsonObjectConst m : doc.as<JsonArray>())
        if (strcmp(m["type"] | "", type) == 0) return m["id"] | "";
    return "";
}

// Ensures NetworkModule + WifiStaModule + WifiApModule are in the module list.
// Must be called before server.begin() so the lwIP TCP/IP stack is initialised.
// Safe to call on every boot — exits immediately if a NetworkModule already exists.
inline void ensureNetworkModules(ModuleManager& mm) {
    if (hasModuleType(mm, "NetworkModule")) return;
    printf("[AppSetup] no Network found — adding network + AP + STA modules\n");
    JsonDocument apInputs;
    apInputs["network"] = "network1";
    mm.addModule("NetworkModule", "network1",
                 JsonObjectConst{}, JsonObjectConst{}, 1, "");
    mm.addModule("WifiStaModule", "sta1",
                 JsonObjectConst{}, JsonObjectConst{}, 1, "network1");
    mm.addModule("WifiApModule", "ap1",
                 JsonObjectConst{}, apInputs.as<JsonObjectConst>(), 1, "network1");
    mm.saveAllState();
}

// Ensures a complete default pixel pipeline exists on every boot.
// If no DriverLayer is present the full default pipeline is created:
//   driver1 (DriverLayer) + grid1 (GridLayout, child of driver1)
//   + effects1 (EffectsLayer, standalone — auto-wires to driver1)
//   + ripples1 (RipplesEffectModule, child of effects1)
//   + preview1 (PreviewModule, child of driver1)
// If a DriverLayer exists but EffectsLayer or PreviewModule are missing,
// only the absent pieces are added.
// SystemStatus is always created top-level if not present.
// Safe to call on every boot — each type is skipped when already present.
inline void ensureDefaultPipeline(ModuleManager& mm) {
    bool hasDriver  = hasModuleType(mm, "DriverLayer");
    bool hasEffects = hasModuleType(mm, "EffectsLayer");
    bool hasPreview = hasModuleType(mm, "PreviewModule");

    if (!hasDriver) {
        printf("[AppSetup] no DriverLayer found — creating default pipeline\n");
        mm.addModule("DriverLayer",         "driver1",
                     JsonObjectConst{}, JsonObjectConst{}, 1, "");
        mm.addModule("GridLayout",          "grid1",
                     JsonObjectConst{}, JsonObjectConst{}, 1, "driver1");
        // EffectsLayer added standalone: auto-wires to driver1 as pixel source.
        mm.addModule("EffectsLayer",        "effects1",
                     JsonObjectConst{}, JsonObjectConst{}, 1, "");
        mm.addModule("RipplesEffectModule", "ripples1",
                     JsonObjectConst{}, JsonObjectConst{}, 1, "effects1");
        mm.addModule("PreviewModule",       "preview1",
                     JsonObjectConst{}, JsonObjectConst{}, 1, "driver1");
        return; // everything created; no need for the partial checks below
    }

    // DriverLayer already exists — add only what is missing.
    std::string driverId = firstModuleIdOfType(mm, "DriverLayer");

    if (!hasEffects) {
        printf("[AppSetup] no EffectsLayer found — adding effects1 + ripples1\n");
        mm.addModule("EffectsLayer",        "effects1",
                     JsonObjectConst{}, JsonObjectConst{}, 1, "");
        mm.addModule("RipplesEffectModule", "ripples1",
                     JsonObjectConst{}, JsonObjectConst{}, 1, "effects1");
    }

    if (!hasPreview) {
        printf("[AppSetup] no PreviewModule found — adding preview1 (parent=%s)\n",
               driverId.c_str());
        mm.addModule("PreviewModule", "preview1",
                     JsonObjectConst{}, JsonObjectConst{}, 1,
                     driverId.c_str());
    }
}

inline void ensureInfraModules(ModuleManager& mm) {
    ensureDefaultPipeline(mm);
    if (!hasModuleType(mm, "SystemStatus")) {
        printf("[AppSetup] no SystemStatus found — adding sysinfo1\n");
        mm.addModule("SystemStatus", "sysinfo1",
                     JsonObjectConst{}, JsonObjectConst{}, 1, "");
    }
}

// Wire routes, start servers, create FreeRTOS tasks.
// wsPushFn:    optional callback assigned to g_logWsPushFn so LOG_* calls reach WebSocket clients.
// firstBootFn: optional callback invoked after network setup; use it to add the app's default
//              modules on first boot (guard with hasModuleType to skip on subsequent boots).
void embeddedSetup(ModuleManager& mm, Scheduler& scheduler,
                   HttpServer& server, WsServer& ws,
                   void(*wsPushFn)(const char*)       = nullptr,
                   void(*firstBootFn)(ModuleManager&) = nullptr);

} // namespace pal

#endif // ARDUINO || IDF_VER
