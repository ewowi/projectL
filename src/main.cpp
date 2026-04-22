// projectMM — entry point
// See docs/development/release-01.md for the development history.

#include "core/AppVersion.h"
#include "core/Logger.h"
#include "core/Scheduler.h"
#include "core/ModuleManager.h"
#include "core/HttpServer.h"
#include "core/WsServer.h"
#include "pal/Pal.h"
#include <ArduinoJson.h>

// Shared log-to-WS glue: set after WS server starts on both platforms.
static WsServer* s_wsLog = nullptr;
static void wsPushLog(const char* msg) {
    if (!s_wsLog || !s_wsLog->hasClients()) return;
    char frame[192];
    int n = 0;
    n += snprintf(frame + n, (int)sizeof(frame) - n, "{\"t\":\"log\",\"m\":\"");
    for (const char* p = msg; *p && n < (int)sizeof(frame) - 4; ++p) {
        if (*p == '"' || *p == '\\') frame[n++] = '\\';
        frame[n++] = *p;
    }
    if (n < (int)sizeof(frame) - 2) { frame[n++] = '"'; frame[n++] = '}'; frame[n] = '\0'; }
    s_wsLog->broadcastText(std::string(frame));
}

#if defined(ARDUINO) || defined(IDF_VER)

#include "core/AppSetup.h"

Scheduler     scheduler;
ModuleManager mm(scheduler);
HttpServer    server(80);
WsServer      ws;

#if defined(ARDUINO)
void setup() {
    Serial.begin(115200);
    delay(1500);
    s_wsLog = &ws;
    pal::embeddedSetup(mm, scheduler, server, ws, wsPushLog);
}
void loop() { pal::suspend_forever(); }

#else  // IDF_VER
extern "C" void app_main() {
    s_wsLog = &ws;
    pal::embeddedSetup(mm, scheduler, server, ws, wsPushLog);
    pal::suspend_forever();
}
#endif

#else  // PC / Raspberry Pi

#include <cstdio>
#include <cstring>
#include "core/AppRoutes.h"

int main(int argc, char* argv[]) {
    bool     verbose      = false;
    uint32_t count        = 0;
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
    //   --count N  → Health  (CI / automated mode)
    //   server     → None    (silent; startup printf always shows)
    //   --verbose  → Setup   (all lifecycle messages)
    if (logLevelSet) {
        // already set above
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

    if (!verbose && count == 0) scheduler.setHealthInterval(10000000LL, 0);

    mm.setup();
    scheduler.setup();

    s_wsLog = &ws;
    g_logWsPushFn = wsPushLog;
    registerCoreRoutes(mm, server);
    server.begin();
    ws.begin();

    printf("[main] HTTP on http://localhost:80  WS on ws://localhost:81\n");
    fflush(stdout);

    uint32_t tick     = 0;
    uint32_t lastWsMs = 0;
    uint32_t lastPixMs = 0;

    while (count == 0 || tick < count) {
        { auto lk = mm.beginTick(); scheduler.loop(); }
        mm.flushIfDirty();

        uint32_t now = pal::millis();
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
