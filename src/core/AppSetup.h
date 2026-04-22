#pragma once
// Embedded entry-point helper — not compiled on PC.
#if defined(ARDUINO) || defined(IDF_VER)

class ModuleManager;
class Scheduler;
class HttpServer;
class WsServer;

namespace pal {
    // Wire routes, start servers, create FreeRTOS tasks.
    // wsPushFn: optional callback assigned to g_logWsPushFn so LOG_* calls reach WebSocket clients.
    void embeddedSetup(ModuleManager& mm, Scheduler& scheduler,
                       HttpServer& server, WsServer& ws,
                       void(*wsPushFn)(const char*) = nullptr);
}

#endif // ARDUINO || IDF_VER
