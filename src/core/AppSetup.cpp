#if defined(ARDUINO) || defined(IDF_VER)

#include "core/AppSetup.h"
#include "core/AppRoutes.h"
#include "core/AppVersion.h"
#include "core/Logger.h"
#include "core/Scheduler.h"
#include "core/ModuleManager.h"
#include "core/HttpServer.h"
#include "core/WsServer.h"
#include "pal/Pal.h"
#include <ArduinoJson.h>
#include <vector>

// File-scope pointers set by embeddedSetup() and used by both task functions.
static ModuleManager* s_mm       = nullptr;
static Scheduler*     s_sched    = nullptr;
static WsServer*      s_ws       = nullptr;
static void*          s_frameSem = nullptr;

// Ensures NetworkModule + WifiApModule + WifiStaModule always exist.
// Without these the device has no AP and becomes unreachable after a full state wipe.
// Also initialises the lwIP TCP/IP stack (via WifiApModule::setup) so server.begin()
// can safely call tcpip_api_call — must be called before server.begin().
void pal::ensureNetworkModules(ModuleManager& mm) {
    JsonDocument doc;
    mm.getModulesJson(doc.to<JsonArray>());
    for (JsonObjectConst m : doc.as<JsonArray>()) {
        if (strcmp(m["type"] | "", "NetworkModule") == 0) return;
    }
    printf("[main] no Network found — adding network + AP + STA modules\n");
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

// Core 0: run the effects pipeline, then signal Core 1 that a new frame is ready.
static void effectsTask(void*) {
    for (;;) {
        { auto lk = s_mm->beginTick(); s_sched->loopCore(0); }
        pal::sem_give(s_frameSem);
        pal::yield();
    }
}

// Core 1: wait for a blended frame from Core 0, run output drivers,
// then handle WS broadcast and state flush.
static void driverTask(void*) {
    uint32_t lastWsMs  = 0;
    uint32_t lastPixMs = 0;
    static std::vector<uint8_t> pixBuf;

    for (;;) {
        pal::sem_take(s_frameSem, 100);
        { auto lk = s_mm->beginTick(); s_sched->loopCore(1); s_sched->tickPeriodic(); }
        s_mm->flushIfDirty();
        s_ws->tick();

        uint32_t now = pal::millis();
        if (s_ws->hasClients()) {
            if (now - lastWsMs >= 20) {
                lastWsMs = now;
                JsonDocument doc;
                s_mm->getStateJson(doc.to<JsonArray>());
                std::string stateMsg;
                serializeJson(doc, stateMsg);
                s_ws->broadcastText(stateMsg);
            }
            if (now - lastPixMs >= 20) {
                lastPixMs = now;
                if (s_mm->pixelSnapshot(pixBuf))
                    s_ws->broadcastBinary(pixBuf.data(), pixBuf.size());
            }
        }
        pal::yield();
    }
}

void pal::embeddedSetup(ModuleManager& mm, Scheduler& scheduler,
                        HttpServer& server, WsServer& ws,
                        void(*wsPushFn)(const char*)) {
    s_mm    = &mm;
    s_sched = &scheduler;
    s_ws    = &ws;

    {
        uint8_t mac[6] = {};
        esp_efuse_mac_get_default(mac);
        char devName[9];
        snprintf(devName, sizeof(devName), "MM-%02X%02X", mac[4], mac[5]);
        printf("projectMM hello [" BUILD_TARGET "] device=%s version=" APP_VERSION "\n", devName);
    }

    bool fsOk = pal::fs_begin();
    printf("LittleFS: %s\n", fsOk ? "mounted" : "mount+format failed");

    mm.setup();
    scheduler.setup();
    printf("Scheduler setup complete\n");

    pal::ensureNetworkModules(mm);
    mm.saveAllState();

    registerCoreRoutes(mm, server);
    ws.begin();
    if (wsPushFn) g_logWsPushFn = wsPushFn;
    server.begin();
    printf("HTTP listening on :80\n");
    printf("WS listening on :81\n");

    s_frameSem = pal::sem_binary_create();
    pal::task_create_pinned(effectsTask, "effects", 8192, nullptr, 1, 0);
    pal::task_create_pinned(driverTask,  "drivers", 8192, nullptr, 2, 1);
}

#endif // ARDUINO || IDF_VER
