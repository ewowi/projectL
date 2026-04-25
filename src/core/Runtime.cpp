#if defined(ARDUINO) || defined(IDF_VER)

  #include "core/Runtime.h"

  #include <ArduinoJson.h>

  #include "core/AppSetup.h"
  #include "core/HttpServer.h"
  #include "core/Scheduler.h"
  #include "core/WsServer.h"
  #include "pal/Pal.h"

namespace projectMM {

static Scheduler s_scheduler;
static ModuleManager s_mm(s_scheduler);
static HttpServer s_server(80);
static WsServer s_ws;

static void wsPushLog(const char* msg) { s_ws.broadcastLog(msg); }

ModuleManager& mm() { return s_mm; }

void setup(void (*firstBootFn)(ModuleManager&)) {
  pal::embeddedSetup(s_mm, s_scheduler, s_server, s_ws, wsPushLog, firstBootFn);
}

void loop() { pal::suspend_forever(); }

}  // namespace projectMM

#endif  // ARDUINO || IDF_VER
