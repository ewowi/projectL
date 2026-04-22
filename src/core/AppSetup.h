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

// Ensures NetworkModule + WifiStaModule + WifiApModule are in the module list.
// Must be called before server.begin() so the lwIP TCP/IP stack is initialised.
// Safe to call on every boot — exits immediately if a NetworkModule already exists.
inline void ensureNetworkModules(ModuleManager& mm) {
    JsonDocument doc;
    mm.getModulesJson(doc.to<JsonArray>());
    for (JsonObjectConst m : doc.as<JsonArray>())
        if (strcmp(m["type"] | "", "NetworkModule") == 0) return;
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

// Wire routes, start servers, create FreeRTOS tasks.
// wsPushFn: optional callback assigned to g_logWsPushFn so LOG_* calls reach WebSocket clients.
void embeddedSetup(ModuleManager& mm, Scheduler& scheduler,
                   HttpServer& server, WsServer& ws,
                   void(*wsPushFn)(const char*) = nullptr);

} // namespace pal

#endif // ARDUINO || IDF_VER
