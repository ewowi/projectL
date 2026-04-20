// projectMM — entry point
// Phase 11: WebSocket live state push + WebGL pixel previewer.
// HTTP server (port 80): REST endpoints + embedded frontend (Phase 10).
// WsServer (port 81): JSON state push + binary pixel frames after each tick.
// See docs/development/release-01.md for the development history.

#include "core/Scheduler.h"
#include "core/ModuleManager.h"
#include "core/HttpServer.h"
#include "core/WsServer.h"
#include "frontend/frontend_bundle.h"
#include <ArduinoJson.h>

#ifdef ARDUINO
#include <Arduino.h>
#include <LittleFS.h>
#include <esp_mac.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static void schedulerTask(void*);

Scheduler     scheduler;
ModuleManager mm(scheduler);
HttpServer    server(80);
WsServer      ws;

// Ensures Network + WifiAp (+ WifiSta) always exist.
// Called on every boot: if the user deleted all network modules the device
// would have no AP and be unreachable.  Adding the modules here lets the
// modules themselves handle all WiFi — no raw WiFi calls in main.cpp.
static void ensureNetworkModules(ModuleManager& mm) {
    JsonDocument doc;
    mm.getModulesJson(doc.to<JsonArray>());
    for (JsonObjectConst m : doc.as<JsonArray>()) {
        if (strcmp(m["type"] | "", "NetworkModule") == 0) return;  // already present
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

static void registerRoutes(ModuleManager& mm, HttpServer& server) {
    server.onGet("/", [](const std::string&) {
        return HttpResponse{200, "text/html", std::string(FRONTEND_HTML)};
    });

    server.onGet("/api/modules", [&mm](const std::string&) {
        JsonDocument doc;
        mm.getModulesJson(doc.to<JsonArray>());
        std::string body;
        serializeJson(doc, body);
        return HttpResponse{200, "application/json", body};
    });

    // GET /api/types — list all registered module type names for the UI picker.
    server.onGet("/api/types", [&mm](const std::string&) {
        JsonDocument doc;
        mm.getTypesJson(doc.to<JsonArray>());
        std::string body;
        serializeJson(doc, body);
        return HttpResponse{200, "application/json", body};
    });

    server.onPost("/api/control", [&mm](const std::string& body) {
        JsonDocument doc;
        if (deserializeJson(doc, body)) {
            return HttpResponse{400, "application/json", R"({"ok":false,"error":"bad json"})"};
        }
        const char* id  = doc["id"]  | "";
        const char* key = doc["key"] | "";
        bool ok = mm.setModuleControl(id, key, doc["value"].as<JsonVariantConst>());
        return HttpResponse{ok ? 200 : 404, "application/json",
                            ok ? R"({"ok":true})" : R"({"ok":false,"error":"not found"})"};
    });

    // POST /api/modules — add a module at runtime.
    // Body: { "type": "SineEffect", "id": "sine2", "parent_id": "producer1",
    //         "props": {...}, "inputs": {...} }
    server.onPost("/api/modules", [&mm](const std::string& body) {
        JsonDocument doc;
        if (deserializeJson(doc, body))
            return HttpResponse{400, "application/json", R"({"ok":false,"error":"bad json"})"};
        const char* type     = doc["type"]      | "";
        const char* id       = doc["id"]        | "";
        const char* parentId = doc["parent_id"] | "";
        if (!type[0] || !id[0])
            return HttpResponse{400, "application/json", R"({"ok":false,"error":"type and id required"})"};
        uint8_t core = doc["core"] | uint8_t(1);
        bool ok = mm.addModule(type, id,
                               doc["props"].as<JsonObjectConst>(),
                               doc["inputs"].as<JsonObjectConst>(),
                               core, parentId);
        return HttpResponse{ok ? 201 : 409, "application/json",
                            ok ? R"({"ok":true})" : R"({"ok":false,"error":"id exists, unknown type, or invalid parent"})"};
    });

    // GET /api/test — live per-module health reports (same schema as test-results.json).
    server.onGet("/api/test", [&mm](const std::string&) {
        JsonDocument doc;
        mm.getHealthJson(doc.to<JsonObject>());
        std::string body;
        serializeJson(doc, body);
        return HttpResponse{200, "application/json", body};
    });

    // GET /api/system — system metrics from SystemStatusModule + compact per-module timing+health.
    server.onGet("/api/system", [&mm](const std::string&) {
        JsonDocument doc;
        JsonObject root = doc.to<JsonObject>();
        mm.fillSystemJson(root);
        mm.getSystemModulesJson(root["modules"].to<JsonArray>());
        std::string body;
        serializeJson(doc, body);
        return HttpResponse{200, "application/json", body};
    });

    // DELETE /api/modules/<id> — remove a module at runtime.
    server.onDelete("/api/modules/.+", [&mm](const std::string& path) {
        static const char* prefix = "/api/modules/";
        std::string id = path.size() > strlen(prefix) ? path.substr(strlen(prefix)) : "";
        if (id.empty())
            return HttpResponse{400, "application/json", R"({"ok":false,"error":"id required"})"};
        switch (mm.removeModule(id.c_str())) {
            case RemoveResult::Ok:
                return HttpResponse{200, "application/json", R"({"ok":true})"};
            case RemoveResult::HasChildren:
                return HttpResponse{409, "application/json", R"({"ok":false,"error":"module has children — remove children first"})"};
            case RemoveResult::Permanent:
                return HttpResponse{403, "application/json", R"({"ok":false,"error":"permanent module"})"};
            default:
                return HttpResponse{404, "application/json", R"({"ok":false,"error":"not found"})"};
        }
    });
}

void setup() {
    Serial.begin(115200);
    delay(1500);
    {
        uint8_t mac[6] = {};
        esp_efuse_mac_get_default(mac);
        char devName[9];
        snprintf(devName, sizeof(devName), "MM-%02X%02X", mac[4], mac[5]);
        printf("projectMM hello [" BUILD_TARGET "] device=%s\n", devName);
    }

    // format_on_fail=true: auto-format on first boot with a new partition table.
    bool fsOk = LittleFS.begin(true);
    printf("LittleFS: %s\n", fsOk ? "mounted" : "mount+format failed");

    mm.setup();
    scheduler.setup();
    printf("Scheduler setup complete\n");
    mm.saveAllState();

    // Guarantee the device is always reachable: add Network + WifiAp
    // if they are absent (fresh install, or user deleted all network modules).
    ensureNetworkModules(mm);

    registerRoutes(mm, server);
    ws.begin();     // WS must start before HTTP so clients connecting after
    server.begin(); // the HTTP server is up always find the WS port ready.
    printf("HTTP listening on :80\n");
    printf("WS listening on :81\n");

    // Spawn scheduler on CPU 1 (APP_CPU). vTaskDelay(1) in the task loop yields
    // every tick so async_tcp (also CPU 1, priority 5) can run and reset its WDT.
    // CPU 0 (PRO_CPU) is left undisturbed for the WiFi/LwIP stack.
    xTaskCreatePinnedToCore(schedulerTask, "scheduler", 8192, nullptr, 1, nullptr, 1);
}

// Scheduler task runs on CPU 0, leaving CPU 1 free for async_tcp (ESPAsyncWebServer).
// The Arduino loopTask (CPU 1) is parked immediately after setup() completes.
static void schedulerTask(void*) {
    uint32_t lastWsMs     = 0;
    uint32_t lastPixMs    = 0;
    uint32_t lastTimingMs = 0;
    uint32_t tick         = 0;
    static std::vector<uint8_t> pixBuf;

    for (;;) {
        { auto lk = mm.beginTick(); scheduler.loop(); }
        mm.flushIfDirty();
        ws.tick();

        // Broadcast state + pixels at 50 Hz (20 ms).
        uint32_t now = millis();
        if (ws.hasClients()) {
            if (now - lastWsMs >= 20) {
                lastWsMs = now;
                JsonDocument doc;
                mm.getStateJson(doc.to<JsonArray>());
                std::string stateMsg;
                serializeJson(doc, stateMsg);
                ws.broadcastText(stateMsg);
            }
            if (now - lastPixMs >= 20) {
                lastPixMs = now;
                if (mm.pixelSnapshot(pixBuf))
                    ws.broadcastBinary(pixBuf.data(), pixBuf.size());
            }
        }

        ++tick;
        if (now - lastTimingMs >= 10000) {
            lastTimingMs = now;
            scheduler.printTimings();
            scheduler.printSizes();
        }

        // Yield 1 tick (~1 ms) so IDLE0 can run and reset the task watchdog.
        // Without this, our tight loop starves IDLE0 on CPU 0.
        vTaskDelay(1);
    }
}

void loop() {
    // Parked — all work happens in schedulerTask (CPU 0).
    vTaskDelay(portMAX_DELAY);
}

#else  // PC / rPi

#include <cstdio>
#include <chrono>
#include <cstring>
#include "core/Logger.h"

static uint32_t nowMs() {
    using namespace std::chrono;
    return (uint32_t)duration_cast<milliseconds>(
        steady_clock::now().time_since_epoch()).count();
}

static void registerRoutes(ModuleManager& mm, HttpServer& server) {
    server.onGet("/", [](const std::string&) {
        return HttpResponse{200, "text/html", std::string(FRONTEND_HTML)};
    });

    server.onGet("/api/modules", [&mm](const std::string&) {
        JsonDocument doc;
        mm.getModulesJson(doc.to<JsonArray>());
        std::string body;
        serializeJson(doc, body);
        return HttpResponse{200, "application/json", body};
    });

    // GET /api/types — list all registered module type names for the UI picker.
    server.onGet("/api/types", [&mm](const std::string&) {
        JsonDocument doc;
        mm.getTypesJson(doc.to<JsonArray>());
        std::string body;
        serializeJson(doc, body);
        return HttpResponse{200, "application/json", body};
    });

    server.onPost("/api/control", [&mm](const std::string& body) {
        JsonDocument doc;
        if (deserializeJson(doc, body)) {
            return HttpResponse{400, "application/json", R"({"ok":false,"error":"bad json"})"};
        }
        const char* id  = doc["id"]  | "";
        const char* key = doc["key"] | "";
        bool ok = mm.setModuleControl(id, key, doc["value"].as<JsonVariantConst>());
        return HttpResponse{ok ? 200 : 404, "application/json",
                            ok ? R"({"ok":true})" : R"({"ok":false,"error":"not found"})"};
    });

    // POST /api/modules — add a module at runtime.
    // Body: { "type": "SineEffect", "id": "sine2", "parent_id": "producer1",
    //         "props": {...}, "inputs": {...} }
    server.onPost("/api/modules", [&mm](const std::string& body) {
        JsonDocument doc;
        if (deserializeJson(doc, body))
            return HttpResponse{400, "application/json", R"({"ok":false,"error":"bad json"})"};
        const char* type     = doc["type"]      | "";
        const char* id       = doc["id"]        | "";
        const char* parentId = doc["parent_id"] | "";
        if (!type[0] || !id[0])
            return HttpResponse{400, "application/json", R"({"ok":false,"error":"type and id required"})"};
        uint8_t core = doc["core"] | uint8_t(1);
        bool ok = mm.addModule(type, id,
                               doc["props"].as<JsonObjectConst>(),
                               doc["inputs"].as<JsonObjectConst>(),
                               core, parentId);
        return HttpResponse{ok ? 201 : 409, "application/json",
                            ok ? R"({"ok":true})" : R"({"ok":false,"error":"id exists, unknown type, or invalid parent"})"};
    });

    // GET /api/system — system metrics from SystemStatusModule + compact per-module timing+health.
    server.onGet("/api/system", [&mm](const std::string&) {
        JsonDocument doc;
        JsonObject root = doc.to<JsonObject>();
        mm.fillSystemJson(root);
        mm.getSystemModulesJson(root["modules"].to<JsonArray>());
        std::string body;
        serializeJson(doc, body);
        return HttpResponse{200, "application/json", body};
    });

    // GET /api/test — serve test-results.json if present, else live module health.
    server.onGet("/api/test", [&mm](const std::string&) {
        FILE* f = fopen("deploy/test/test-results.json", "r");
        if (f) {
            fseek(f, 0, SEEK_END); long sz = ftell(f); rewind(f);
            std::string body(sz, '\0');
            if (fread(&body[0], 1, sz, f) == (size_t)sz) {
                fclose(f);
                return HttpResponse{200, "application/json", body};
            }
            fclose(f);
        }
        JsonDocument doc;
        mm.getHealthJson(doc.to<JsonObject>());
        std::string body;
        serializeJson(doc, body);
        return HttpResponse{200, "application/json", body};
    });

    // DELETE /api/modules/<id> — remove a module at runtime.
    server.onDelete("/api/modules/(.+)", [&mm](const std::string& path) {
        static const char* prefix = "/api/modules/";
        std::string id = path.size() > strlen(prefix) ? path.substr(strlen(prefix)) : "";
        if (id.empty())
            return HttpResponse{400, "application/json", R"({"ok":false,"error":"id required"})"};
        switch (mm.removeModule(id.c_str())) {
            case RemoveResult::Ok:
                return HttpResponse{200, "application/json", R"({"ok":true})"};
            case RemoveResult::HasChildren:
                return HttpResponse{409, "application/json", R"({"ok":false,"error":"module has children — remove children first"})"};
            case RemoveResult::Permanent:
                return HttpResponse{403, "application/json", R"({"ok":false,"error":"permanent module"})"};
            default:
                return HttpResponse{404, "application/json", R"({"ok":false,"error":"not found"})"};
        }
    });
}

int main(int argc, char* argv[]) {
    bool     verbose      = false;
    uint32_t count        = 0;     // 0 = run forever
    bool     logLevelSet  = false;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--verbose") == 0 || strcmp(argv[i], "-v") == 0) {
            verbose = true;
        } else if (strcmp(argv[i], "--count") == 0 && i + 1 < argc) {
            count = (uint32_t)atoi(argv[++i]);
        } else if (strcmp(argv[i], "--log-level") == 0 && i + 1 < argc) {
            if (logLevelFromString(argv[++i], g_logLevel))
                logLevelSet = true;
            else
                printf("[main] unknown log level '%s'; using default\n", argv[i]);
        }
    }

    // Log level defaults:
    //   --count N (CI / automated mode) → Health  (HEALTH lines only, no setup noise)
    //   server mode (no --count)        → None    (silent; startup printf always shows)
    //   --verbose                       → Setup   (all lifecycle messages)
    //   --log-level <name>              → explicit override
    if (logLevelSet) {
        // already set above — nothing to do
    } else if (verbose) {
        g_logLevel = LogLevel::Setup;
    } else if (count > 0) {
        g_logLevel = LogLevel::Health;
    } else {
        g_logLevel = LogLevel::None;
    }

    printf("projectMM hello [" BUILD_TARGET "]\n");

    Scheduler     scheduler;
    ModuleManager mm(scheduler);
    HttpServer    server(80);
    WsServer      ws;

    // In count mode (automated testing) always run health checks so tests can
    // observe HEALTH lines.  In server mode without --verbose, disable them to
    // keep the long-running log quiet.
    if (!verbose && count == 0) scheduler.setHealthInterval(10000000LL, 0);

    mm.setup();
    scheduler.setup();

    registerRoutes(mm, server);
    server.begin();
    ws.begin();

    printf("[main] HTTP on http://localhost:80  WS on ws://localhost:81\n");
    fflush(stdout);

    uint32_t tick         = 0;
    uint32_t lastWsMs     = 0;
    uint32_t lastPixMs    = 0;
    uint32_t lastTimingMs = 0;

    while (count == 0 || tick < count) {
        { auto lk = mm.beginTick(); scheduler.loop(); }
        mm.flushIfDirty();

        // State JSON + pixels at 50 Hz (20 ms).
        uint32_t now = nowMs();
        if (ws.hasClients()) {
            if (now - lastWsMs >= 20) {
                lastWsMs = now;
                JsonDocument doc;
                mm.getStateJson(doc.to<JsonArray>());
                std::string stateMsg;
                serializeJson(doc, stateMsg);
                ws.broadcastText(stateMsg);
            }
            if (now - lastPixMs >= 20) {
                lastPixMs = now;
                static std::vector<uint8_t> pixBuf;
                if (mm.pixelSnapshot(pixBuf))
                    ws.broadcastBinary(pixBuf.data(), pixBuf.size());
            }
        }

        ++tick;
        // Print timings every 10 s (time-based so the interval is independent of fps).
        if (verbose && now - lastTimingMs >= 10000) {
            lastTimingMs = now;
            scheduler.printTimings();
            scheduler.printSizes();
        }
    }

    if (count > 0) {
        scheduler.printTimings();
        scheduler.printSizes();
        scheduler.teardown();
        mm.teardown();
    }
    return 0;
}

#endif
