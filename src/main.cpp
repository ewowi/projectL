// projectMM — entry point
// Phase 11: WebSocket live state push + WebGL pixel previewer.
// HTTP server (port 80): REST endpoints + embedded frontend (Phase 10).
// WsServer (port 81): JSON state push + binary pixel frames after each tick.
// See docs/development/release-01.md for the development history.

#include "core/Scheduler.h"
#include "core/ModuleManager.h"
#include "core/HttpServer.h"
#include "core/WsServer.h"
#include "modules/PreviewModule.h"
#include "frontend/frontend_bundle.h"
#include <ArduinoJson.h>

#ifdef ARDUINO
#include <Arduino.h>
#include <LittleFS.h>
#include <WiFi.h>

// WiFi credentials — keep in a local (git-ignored) header or set here.
// Copy src/wifi_config.h.example to src/wifi_config.h and fill in your SSID/password.
#if __has_include("wifi_config.h")
#  include "wifi_config.h"
#else
#  define WIFI_SSID     "your-ssid"
#  define WIFI_PASSWORD "your-password"
#endif

Scheduler     scheduler;
ModuleManager mm(scheduler, "/modules.json");
HttpServer    server(80);
WsServer      ws;
uint32_t      tick = 0;
uint32_t      lastWsMs = 0;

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
}

void setup() {
    Serial.begin(115200);
    delay(1500);
    printf("projectMM hello\n");

    LittleFS.begin();
    mm.setup();
    scheduler.setup();
    mm.saveAllState();

    // Start WiFi then HTTP server.
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    printf("[WiFi] connecting");
    for (int i = 0; i < 20 && WiFi.status() != WL_CONNECTED; ++i) {
        delay(500);
        printf(".");
    }
    if (WiFi.status() == WL_CONNECTED) {
        printf("\n[WiFi] connected: %s\n", WiFi.localIP().toString().c_str());
        registerRoutes(mm, server);
        server.begin();
        ws.begin();
    } else {
        printf("\n[WiFi] failed — HTTP server not started\n");
    }
}

void loop() {
    scheduler.loop();
    mm.flushIfDirty();
    ws.tick();

    // Broadcast state + pixels to WebSocket clients at most every 20 ms (~50 Hz).
    uint32_t now = millis();
    if (ws.hasClients() && now - lastWsMs >= 20) {
        lastWsMs = now;

        JsonDocument doc;
        mm.getStateJson(doc.to<JsonArray>());
        std::string stateMsg;
        serializeJson(doc, stateMsg);
        ws.broadcastText(stateMsg);

        static std::vector<uint8_t> pixBuf;
        if (mm.pixelSnapshot("consumer1", pixBuf))
            ws.broadcastBinary(pixBuf.data(), pixBuf.size());
    }

    if (++tick % 1000 == 0) {
        scheduler.printTimings();
        scheduler.printSizes();
    }
}

#else  // PC / rPi

#include <cstdio>
#include <chrono>
#include <cstring>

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
}

int main(int argc, char* argv[]) {
    bool     verbose = false;
    uint32_t count   = 0;  // 0 = run forever

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--verbose") == 0 || strcmp(argv[i], "-v") == 0) {
            verbose = true;
        } else if (strcmp(argv[i], "--count") == 0 && i + 1 < argc) {
            count = (uint32_t)atoi(argv[++i]);
        }
    }

    printf("projectMM hello\n");

    Scheduler     scheduler;
    ModuleManager mm(scheduler, "modules.json");
    HttpServer    server(80);
    WsServer      ws;

    if (!verbose) scheduler.setHealthInterval(10000000LL, 0);  // disable health checks

    mm.setup();
    scheduler.setup();

    if (!verbose) {
        // Suppress PreviewModule tick log via a non-persisted flag so the
        // logEveryN control value is never modified and state is not corrupted.
        if (StatefulModule* m = mm.findById("preview1"))
            static_cast<PreviewModule*>(m)->setLogging(false);
    }

    registerRoutes(mm, server);
    server.begin();
    ws.begin();

    printf("[main] HTTP on http://localhost:80  WS on ws://localhost:81\n");

    uint32_t tick       = 0;
    uint32_t lastWsMs   = 0;

    while (count == 0 || tick < count) {
        scheduler.loop();
        mm.flushIfDirty();

        // Broadcast WebSocket state at most every 20 ms (~50 Hz).
        uint32_t now = nowMs();
        if (ws.hasClients() && now - lastWsMs >= 20) {
            lastWsMs = now;

            JsonDocument doc;
            mm.getStateJson(doc.to<JsonArray>());
            std::string stateMsg;
            serializeJson(doc, stateMsg);
            ws.broadcastText(stateMsg);

            static std::vector<uint8_t> pixBuf;
            if (mm.pixelSnapshot("consumer1", pixBuf))
                ws.broadcastBinary(pixBuf.data(), pixBuf.size());
        }

        ++tick;
        if (verbose && tick % 1000 == 0) {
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
